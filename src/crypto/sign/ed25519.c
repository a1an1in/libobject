/**
 * @file ed25519.c
 * @Synopsis  Ed25519 签名/验签（RFC 8032），基于共享 Fe25519 域运算
 *
 * 说明：
 *   - 私钥 64 字节 = seed(32) || public(32)（OpenSSH 格式）；
 *   - 标量运算通过 bn_limb / bn_mod（模 L）完成；
 *   - 倍点/加法使用 extended twisted Edwards 坐标（a = -1）。
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/crypto/ed25519.h>
#include <libobject/crypto/fe25519.h>
#include <libobject/core/utils/bn/big_number.h>
#include <libobject/core/utils/bn/bn_limb.h>
#include <libobject/encoding/Digest_Sha512.h>

/* ---------------- 常量 ---------------- */

/* d = -121665/121666 mod p（小端编码） */
static const uint8_t __d_le[32] = {
    0xa3, 0x78, 0x59, 0x13, 0xca, 0x4d, 0xeb, 0x75,
    0xab, 0xd8, 0x41, 0x41, 0x4d, 0x0a, 0x70, 0x00,
    0x98, 0xe8, 0x79, 0x77, 0x79, 0x40, 0xc7, 0x8c,
    0x73, 0xfe, 0x6f, 0x2b, 0xee, 0x6c, 0x03, 0x52
};

/* sqrt(-1) mod p */
static const uint8_t __sqrtm1_le[32] = {
    0xb0, 0xa0, 0x0e, 0x4a, 0x27, 0x1b, 0xee, 0xc4,
    0x78, 0xe4, 0x2f, 0xad, 0x06, 0x18, 0x43, 0x2f,
    0xa7, 0xd7, 0xfb, 0x3d, 0x99, 0x00, 0x4d, 0x2b,
    0x0b, 0xdf, 0xc1, 0x4f, 0x80, 0x24, 0x83, 0x2b
};

/* 基点 B 的编码（y = 4/5，x 为正） */
static const uint8_t __base_le[32] = {
    0x58, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
    0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
    0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66,
    0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66
};

/* 群阶 L = 2^252 + 27742317777372353535851937790883648493（大端，供 bn_mod 用） */
static const uint8_t __L_be[32] = {
    0x10,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x14, 0xde, 0xf9, 0xde, 0xa2, 0xf7, 0x9c, 0xd6,
    0x58, 0x12, 0x63, 0x1a, 0x5c, 0xf5, 0xd3, 0xed
};

static fe25519 __ed_d;
static fe25519 __ed_d2;
static fe25519 __ed_sqrtm1;
static int __ed_consts_ready;

static void __ed_init_consts(void)
{
    if (__ed_consts_ready) {
        return;
    }
    fe25519_from_bytes(&__ed_d, __d_le);
    fe25519_add(&__ed_d2, &__ed_d, &__ed_d);
    fe25519_from_bytes(&__ed_sqrtm1, __sqrtm1_le);
    __ed_consts_ready = 1;
}

/* ---------------- 群运算（extended 坐标） ---------------- */

typedef struct {
    fe25519 X, Y, Z, T;
} ge_p3;

static void ge_identity(ge_p3 *r)
{
    fe25519_zero(&r->X);
    fe25519_one(&r->Y);
    fe25519_one(&r->Z);
    fe25519_zero(&r->T);
}

/* r = p + q（r 可与 p/q 重叠：所有输入先读到局部变量） */
static void ge_add(ge_p3 *r, const ge_p3 *p, const ge_p3 *q)
{
    fe25519 a, b, c, d, e, f, g, h, t;
    fe25519 ypx1, ymx1, ypx2, ymx2;

    fe25519_add(&ypx1, &p->Y, &p->X);
    fe25519_sub(&ymx1, &p->Y, &p->X);
    fe25519_add(&ypx2, &q->Y, &q->X);
    fe25519_sub(&ymx2, &q->Y, &q->X);

    fe25519_mul(&a, &ymx1, &ymx2);
    fe25519_mul(&b, &ypx1, &ypx2);
    fe25519_mul(&t, &p->T, &__ed_d2);
    fe25519_mul(&c, &t, &q->T);
    fe25519_mul(&d, &p->Z, &q->Z);
    fe25519_add(&d, &d, &d);

    fe25519_sub(&e, &b, &a);
    fe25519_sub(&f, &d, &c);
    fe25519_add(&g, &d, &c);
    fe25519_add(&h, &b, &a);

    fe25519_mul(&r->X, &e, &f);
    fe25519_mul(&r->Y, &g, &h);
    fe25519_mul(&r->T, &e, &h);
    fe25519_mul(&r->Z, &f, &g);
}

/* r = 2p（a = -1 的 dbl-2008-hwcd 公式） */
static void ge_dbl(ge_p3 *r, const ge_p3 *p)
{
    fe25519 a, b, c, e, f, g, h, t, h_ab, zero;

    fe25519_sq(&a, &p->X);
    fe25519_sq(&b, &p->Y);
    fe25519_sq(&c, &p->Z);
    fe25519_add(&c, &c, &c);              /* C = 2 Z^2 */
    fe25519_add(&h_ab, &a, &b);           /* A + B */

    fe25519_add(&t, &p->X, &p->Y);
    fe25519_sq(&t, &t);
    fe25519_sub(&e, &t, &h_ab);           /* E = (X+Y)^2 - A - B */

    fe25519_sub(&g, &b, &a);              /* G = B - A（a = -1） */
    fe25519_sub(&f, &g, &c);              /* F = G - C */
    fe25519_zero(&zero);
    fe25519_sub(&h, &zero, &h_ab);        /* H = -(A + B) */

    fe25519_mul(&r->X, &e, &f);
    fe25519_mul(&r->Y, &g, &h);
    fe25519_mul(&r->T, &e, &h);
    fe25519_mul(&r->Z, &f, &g);
}

/* 解压：失败返回 -1 */
static int ge_from_bytes(ge_p3 *r, const uint8_t s[32])
{
    fe25519 u, v, v3, v7, x, y, t, zero, one;
    uint8_t yb[32];
    int sign;

    memcpy(yb, s, 32);
    sign = (yb[31] >> 7) & 1;
    yb[31] &= 0x7f;
    fe25519_from_bytes(&y, yb);

    fe25519_one(&one);
    fe25519_zero(&zero);

    fe25519_sq(&u, &y);
    fe25519_sub(&u, &u, &one);                   /* u = y^2 - 1 */
    fe25519_sq(&v, &y);
    fe25519_mul(&v, &v, &__ed_d);
    fe25519_add(&v, &v, &one);                   /* v = d*y^2 + 1 */
    if (!fe25519_is_nonzero(&v)) {
        return -1;
    }

    fe25519_sq(&v3, &v);
    fe25519_mul(&v3, &v3, &v);                   /* v^3 */
    fe25519_sq(&v7, &v3);
    fe25519_mul(&v7, &v7, &v);                   /* v^7 */

    fe25519_mul(&t, &u, &v7);
    fe25519_pow2523(&t, &t);
    fe25519_mul(&x, &u, &v3);
    fe25519_mul(&x, &x, &t);                     /* x = u*v^3*(u*v^7)^((p-5)/8) */

    fe25519_sq(&t, &x);
    fe25519_mul(&t, &t, &v);
    fe25519_sub(&t, &t, &u);
    if (fe25519_is_nonzero(&t)) {
        fe25519_mul(&x, &x, &__ed_sqrtm1);
        fe25519_sq(&t, &x);
        fe25519_mul(&t, &t, &v);
        fe25519_sub(&t, &t, &u);
        if (fe25519_is_nonzero(&t)) {
            return -1;                           /* 不是曲线上的点 */
        }
    }

    if (!fe25519_is_nonzero(&x)) {
        if (sign) {
            return -1;                           /* x = 0 时符号位必须为 0 */
        }
    } else if (fe25519_is_negative(&x) != sign) {
        fe25519_sub(&x, &zero, &x);              /* x = -x */
    }

    r->X = x;
    r->Y = y;
    fe25519_one(&r->Z);
    fe25519_mul(&r->T, &x, &y);

    return 1;
}

static void ge_to_bytes(uint8_t s[32], const ge_p3 *p)
{
    fe25519 zi, x, y;

    fe25519_invert(&zi, &p->Z);
    fe25519_mul(&x, &p->X, &zi);
    fe25519_mul(&y, &p->Y, &zi);
    fe25519_to_bytes(s, &y);
    s[31] |= (uint8_t)(fe25519_is_negative(&x) << 7);
}

/* r = scalar * p（简单 double-and-add；签名为非秘密路径，暂未做常数时间加固） */
static void ge_scalarmult(ge_p3 *r, const ge_p3 *p, const uint8_t scalar[32])
{
    int bit;

    ge_identity(r);
    for (bit = 255; bit >= 0; bit--) {
        ge_dbl(r, r);
        if ((scalar[bit >> 3] >> (bit & 7)) & 1) {
            ge_add(r, r, p);
        }
    }
}

static int ge_scalarmult_base(ge_p3 *r, const uint8_t scalar[32])
{
    ge_p3 base;
    int ret;

    ret = ge_from_bytes(&base, __base_le);
    if (ret < 0) {
        return -1;
    }
    ge_scalarmult(r, &base, scalar);

    return 1;
}

/* ---------------- SHA-512 / 标量 ---------------- */

static int __sha512_3(const uint8_t *a, int alen,
                      const uint8_t *b, int blen,
                      const uint8_t *c, int clen,
                      uint8_t out[64])
{
    allocator_t *allocator = allocator_get_default_instance();
    Digest *digest = NULL;
    int ret = 0;

    TRY {
        digest = object_new(allocator, "Digest_Sha512", NULL);
        THROW_IF(digest == NULL, -1);
        EXEC(digest->init(digest));
        if (alen > 0) EXEC(digest->update(digest, a, (unsigned int)alen));
        if (blen > 0) EXEC(digest->update(digest, b, (unsigned int)blen));
        if (clen > 0) EXEC(digest->update(digest, c, (unsigned int)clen));
        EXEC(digest->final(digest, out, 64));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 sha512 failed");
    } FINALLY {
        object_destroy(digest);
    }

    return ret;
}

/* 小端字节串按大端整数取模 L，结果再转回小端 */
static int __scalar_reduce(const uint8_t *in_le, int in_len, uint8_t out_le[32])
{
    uint8_t in_be[64];
    uint8_t out_be[32];
    int i, out_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(in_len <= 0 || in_len > 64, -1);
        for (i = 0; i < in_len; i++) {
            in_be[i] = in_le[in_len - 1 - i];
        }
        EXEC(bn_mod(out_be, sizeof(out_be), &out_len,
                    in_be, in_len, (uint8_t *)__L_be, sizeof(__L_be)));
        THROW_IF(out_len != 32, -1);
        for (i = 0; i < 32; i++) {
            out_le[i] = out_be[31 - i];
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 scalar reduce failed");
    }

    return ret;
}

/* out = (k * a + r) mod L（输入/输出均为小端 32 字节标量） */
static int __scalar_muladd(const uint8_t k_le[32], const uint8_t a_le[32],
                           const uint8_t r_le[32], uint8_t out_le[32])
{
    bn_limb_t kl[8], al[8], rl[16], prod[16];
    uint8_t k_be[32], a_be[32], r_be[32];
    uint8_t prod_be[64], red_be[32];
    int i, out_len = 0;
    int ret = 0;

    TRY {
        for (i = 0; i < 32; i++) {
            k_be[i] = k_le[31 - i];
            a_be[i] = a_le[31 - i];
            r_be[i] = r_le[31 - i];
        }

        bn_limb_from_be(kl, 8, k_be, 32);
        bn_limb_from_be(al, 8, a_be, 32);
        bn_limb_mul(prod, kl, al, 8);            /* 512-bit 乘积 */

        bn_limb_zero(rl, 16);
        bn_limb_from_be(rl, 8, r_be, 32);
        bn_limb_add(prod, prod, rl, 16);         /* 不会溢出 512 位 */

        bn_limb_to_be(prod_be, 64, prod, 16);
        EXEC(bn_mod(red_be, sizeof(red_be), &out_len,
                    prod_be, 64, (uint8_t *)__L_be, sizeof(__L_be)));
        THROW_IF(out_len != 32, -1);

        for (i = 0; i < 32; i++) {
            out_le[i] = red_be[31 - i];
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 scalar muladd failed");
    }

    return ret;
}

static void __clamp(uint8_t a[32])
{
    a[0] &= 248;
    a[31] &= 127;
    a[31] |= 64;
}

/* ---------------- 对外接口 ---------------- */

int ed25519_pubkey_from_seed(uint8_t pub[32], const uint8_t seed[32])
{
    uint8_t h[64], a[32];
    ge_p3 A;
    int ret = 0;

    TRY {
        THROW_IF(pub == NULL || seed == NULL, -1);
        __ed_init_consts();

        EXEC(__sha512_3(seed, 32, NULL, 0, NULL, 0, h));
        memcpy(a, h, 32);
        __clamp(a);

        EXEC(ge_scalarmult_base(&A, a));
        ge_to_bytes(pub, &A);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 pubkey_from_seed failed");
    }

    return ret;
}

int ed25519_sign(const uint8_t priv[64], const uint8_t *msg, int msg_len,
                 uint8_t sig[64])
{
    uint8_t h[64], a[32], prefix[32];
    uint8_t rhash[64], khash[64];
    uint8_t r[32], k[32];
    ge_p3 R;
    int ret = 0;

    TRY {
        THROW_IF(priv == NULL || sig == NULL, -1);
        THROW_IF(msg == NULL && msg_len > 0, -1);
        __ed_init_consts();

        /* h = SHA512(seed)：低半部分为标量，高半部分为 nonce 前缀 */
        EXEC(__sha512_3(priv, 32, NULL, 0, NULL, 0, h));
        memcpy(a, h, 32);
        memcpy(prefix, h + 32, 32);
        __clamp(a);

        /* r = SHA512(prefix || M) mod L */
        EXEC(__sha512_3(prefix, 32, msg, msg_len, NULL, 0, rhash));
        EXEC(__scalar_reduce(rhash, 64, r));

        /* R = [r]B */
        EXEC(ge_scalarmult_base(&R, r));
        ge_to_bytes(sig, &R);

        /* k = SHA512(R || A || M) mod L */
        EXEC(__sha512_3(sig, 32, priv + 32, 32, msg, msg_len, khash));
        EXEC(__scalar_reduce(khash, 64, k));

        /* S = (r + k*a) mod L */
        EXEC(__scalar_muladd(k, a, r, sig + 32));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519_sign failed");
    }

    return ret;
}

int ed25519_verify(const uint8_t pub[32], const uint8_t *msg, int msg_len,
                   const uint8_t sig[64])
{
    uint8_t khash[64], k[32];
    uint8_t s_be[32];
    int i, ret = 0;
    ge_p3 A, R, SB, kA, sum;
    uint8_t lhs[32], rhs[32];

    TRY {
        THROW_IF(pub == NULL || sig == NULL, -1);
        THROW_IF(msg == NULL && msg_len > 0, -1);
        __ed_init_consts();

        /* S 必须 < L（小端 -> 大端后比较） */
        for (i = 0; i < 32; i++) {
            s_be[i] = sig[63 - i];
        }
        THROW_IF(memcmp(s_be, __L_be, 32) >= 0, -1);

        THROW_IF(ge_from_bytes(&A, pub) < 0, -1);
        THROW_IF(ge_from_bytes(&R, sig) < 0, -1);

        EXEC(__sha512_3(sig, 32, pub, 32, msg, msg_len, khash));
        EXEC(__scalar_reduce(khash, 64, k));

        EXEC(ge_scalarmult_base(&SB, sig + 32));   /* [S]B */
        ge_scalarmult(&kA, &A, k);                 /* [k]A */
        ge_add(&sum, &R, &kA);                     /* R + [k]A */

        ge_to_bytes(lhs, &SB);
        ge_to_bytes(rhs, &sum);
        THROW_IF(memcmp(lhs, rhs, 32) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519_verify failed");
    }

    return ret;
}

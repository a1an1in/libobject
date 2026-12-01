/**
 * @file X25519.c
 * @Synopsis  X25519（RFC 7748），5×51-bit limb 实现，无外部依赖
 * @author alan lin
 * @version
 */
#include <string.h>
#include <libobject/crypto/X25519.h>

typedef unsigned long long u64;
typedef unsigned __int128  u128;

typedef struct {
    u64 v[5];
} fe25519;

#define MASK51   0x7ffffffffffffULL              /* 2^51 - 1 */
#define FE_P0X2  (0x7ffffffffffedULL * 2)        /* 2*(2^51-19) */
#define FE_PNX2  (0x7ffffffffffffULL * 2)        /* 2*(2^51-1) */

static void fe_zero(fe25519 *h)
{
    memset(h, 0, sizeof(*h));
}

static void fe_one(fe25519 *h)
{
    fe_zero(h);
    h->v[0] = 1;
}

static void fe_add(fe25519 *h, const fe25519 *f, const fe25519 *g)
{
    int i;

    for (i = 0; i < 5; i++) {
        h->v[i] = f->v[i] + g->v[i];
    }
}

static void fe_sub(fe25519 *h, const fe25519 *f, const fe25519 *g)
{
    h->v[0] = f->v[0] + FE_P0X2 - g->v[0];
    h->v[1] = f->v[1] + FE_PNX2 - g->v[1];
    h->v[2] = f->v[2] + FE_PNX2 - g->v[2];
    h->v[3] = f->v[3] + FE_PNX2 - g->v[3];
    h->v[4] = f->v[4] + FE_PNX2 - g->v[4];
}

static void fe_mul(fe25519 *h, const fe25519 *f, const fe25519 *g)
{
    u64 f0 = f->v[0], f1 = f->v[1], f2 = f->v[2], f3 = f->v[3], f4 = f->v[4];
    u64 g0 = g->v[0], g1 = g->v[1], g2 = g->v[2], g3 = g->v[3], g4 = g->v[4];
    u128 t[5];
    u64 c;

    t[0] = (u128)f0 * g0 + 19 * ((u128)f1 * g4 + (u128)f2 * g3 +
                                 (u128)f3 * g2 + (u128)f4 * g1);
    t[1] = (u128)f0 * g1 + (u128)f1 * g0 + 19 * ((u128)f2 * g4 +
                                 (u128)f3 * g3 + (u128)f4 * g2);
    t[2] = (u128)f0 * g2 + (u128)f1 * g1 + (u128)f2 * g0 +
           19 * ((u128)f3 * g4 + (u128)f4 * g3);
    t[3] = (u128)f0 * g3 + (u128)f1 * g2 + (u128)f2 * g1 + (u128)f3 * g0 +
           19 * ((u128)f4 * g4);
    t[4] = (u128)f0 * g4 + (u128)f1 * g3 + (u128)f2 * g2 + (u128)f3 * g1 +
           (u128)f4 * g0;

    t[1] += (u64)(t[0] >> 51); h->v[0] = (u64)t[0] & MASK51;
    t[2] += (u64)(t[1] >> 51); h->v[1] = (u64)t[1] & MASK51;
    t[3] += (u64)(t[2] >> 51); h->v[2] = (u64)t[2] & MASK51;
    t[4] += (u64)(t[3] >> 51); h->v[3] = (u64)t[3] & MASK51;

    c = (u64)(t[4] >> 51);
    h->v[4] = (u64)t[4] & MASK51;
    h->v[0] += 19 * c;
    h->v[1] += h->v[0] >> 51;
    h->v[0] &= MASK51;
}

static void fe_sq(fe25519 *h, const fe25519 *f)
{
    fe_mul(h, f, f);
}

/* 常量时间条件交换：swap=1 时交换，swap=0 时不动 */
static void fe_cswap(fe25519 *a, fe25519 *b, u64 swap)
{
    u64 mask = (u64)0 - swap;
    int i;

    for (i = 0; i < 5; i++) {
        u64 x = (a->v[i] ^ b->v[i]) & mask;
        a->v[i] ^= x;
        b->v[i] ^= x;
    }
}

/* 解码 32 字节小端（最高位按 RFC 7748 忽略） */
static void fe_frombytes(fe25519 *h, const uint8_t s[32])
{
    uint8_t buf[32];
    u64 acc = 0;
    int bits = 0, byte = 0, i;

    memcpy(buf, s, 32);
    buf[31] &= 0x7f;

    for (i = 0; i < 5; i++) {
        while (bits < 51) {
            acc |= (u64)buf[byte++] << bits;
            bits += 8;
        }
        h->v[i] = acc & MASK51;
        acc >>= 51;
        bits -= 51;
    }
}

/* 编码 32 字节小端（先规范化到 [0, p)） */
static void fe_tobytes(uint8_t s[32], const fe25519 *h)
{
    fe25519 t = *h;
    u64 q;
    int i, j;

    t.v[1] += t.v[0] >> 51; t.v[0] &= MASK51;
    t.v[2] += t.v[1] >> 51; t.v[1] &= MASK51;
    t.v[3] += t.v[2] >> 51; t.v[2] &= MASK51;
    t.v[4] += t.v[3] >> 51; t.v[3] &= MASK51;
    t.v[0] += 19 * (t.v[4] >> 51); t.v[4] &= MASK51;
    t.v[1] += t.v[0] >> 51; t.v[0] &= MASK51;

    /* t >= p 时减 p：p = 2^255-19，用 +19 的进位判断 */
    q = (t.v[0] + 19) >> 51;
    q = (t.v[1] + q) >> 51;
    q = (t.v[2] + q) >> 51;
    q = (t.v[3] + q) >> 51;
    q = (t.v[4] + q) >> 51;
    t.v[0] += 19 * q;

    t.v[1] += t.v[0] >> 51; t.v[0] &= MASK51;
    t.v[2] += t.v[1] >> 51; t.v[1] &= MASK51;
    t.v[3] += t.v[2] >> 51; t.v[2] &= MASK51;
    t.v[4] += t.v[3] >> 51; t.v[3] &= MASK51;
    t.v[4] &= MASK51;

    memset(s, 0, 32);
    for (i = 0; i < 5; i++) {
        int base = i * 51;
        for (j = 0; j < 51; j++) {
            if ((t.v[i] >> j) & 1) {
                int bit = base + j;
                s[bit >> 3] |= (uint8_t)(1u << (bit & 7));
            }
        }
    }
}

/* 模逆：z^(p-2)，ref10 的固定平方-乘链 */
static void fe_invert(fe25519 *out, const fe25519 *z)
{
    fe25519 t0, t1, t2, t3;
    int i;

    fe_sq(&t0, z);
    fe_sq(&t1, &t0);
    fe_sq(&t1, &t1);
    fe_mul(&t1, z, &t1);
    fe_mul(&t0, &t0, &t1);
    fe_sq(&t2, &t0);
    fe_mul(&t1, &t1, &t2);
    fe_sq(&t2, &t1);
    for (i = 1; i < 5; i++) fe_sq(&t2, &t2);
    fe_mul(&t1, &t2, &t1);
    fe_sq(&t2, &t1);
    for (i = 1; i < 10; i++) fe_sq(&t2, &t2);
    fe_mul(&t2, &t2, &t1);
    fe_sq(&t3, &t2);
    for (i = 1; i < 20; i++) fe_sq(&t3, &t3);
    fe_mul(&t2, &t3, &t2);
    fe_sq(&t2, &t2);
    for (i = 1; i < 10; i++) fe_sq(&t2, &t2);
    fe_mul(&t1, &t2, &t1);
    fe_sq(&t2, &t1);
    for (i = 1; i < 50; i++) fe_sq(&t2, &t2);
    fe_mul(&t2, &t2, &t1);
    fe_sq(&t3, &t2);
    for (i = 1; i < 100; i++) fe_sq(&t3, &t3);
    fe_mul(&t2, &t3, &t2);
    fe_sq(&t2, &t2);
    for (i = 1; i < 50; i++) fe_sq(&t2, &t2);
    fe_mul(&t1, &t2, &t1);
    fe_sq(&t1, &t1);
    for (i = 1; i < 5; i++) fe_sq(&t1, &t1);
    fe_mul(out, &t1, &t0);
}

/* a24 = 121665（RFC 7748 中的 (486662-2)/4） */
static void fe_a24(fe25519 *h)
{
    fe_zero(h);
    h->v[0] = 121665;
}

int x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32])
{
    uint8_t e[32];
    fe25519 x1, x2, z2, x3, z3;
    fe25519 a, aa, b, bb, ee, c, d, da, cb, t0, t1, a24;
    int pos, swap = 0, nonzero = 0, i;

    if (out == NULL || scalar == NULL || point == NULL) {
        return -1;
    }

    memcpy(e, scalar, 32);
    e[0] &= 248;
    e[31] &= 127;
    e[31] |= 64;

    fe_frombytes(&x1, point);
    fe_one(&x2);
    fe_zero(&z2);
    x3 = x1;
    fe_one(&z3);
    fe_a24(&a24);

    for (pos = 254; pos >= 0; pos--) {
        int bit = (e[pos >> 3] >> (pos & 7)) & 1;

        swap ^= bit;
        fe_cswap(&x2, &x3, (u64)swap);
        fe_cswap(&z2, &z3, (u64)swap);
        swap = bit;

        fe_add(&a, &x2, &z2);
        fe_sq(&aa, &a);
        fe_sub(&b, &x2, &z2);
        fe_sq(&bb, &b);
        fe_sub(&ee, &aa, &bb);
        fe_add(&c, &x3, &z3);
        fe_sub(&d, &x3, &z3);
        fe_mul(&da, &d, &a);
        fe_mul(&cb, &c, &b);
        fe_add(&t0, &da, &cb);
        fe_sq(&x3, &t0);
        fe_sub(&t1, &da, &cb);
        fe_sq(&t1, &t1);
        fe_mul(&z3, &x1, &t1);
        fe_mul(&x2, &aa, &bb);
        fe_mul(&t0, &a24, &ee);
        fe_add(&t0, &t0, &aa);
        fe_mul(&z2, &ee, &t0);
    }

    fe_cswap(&x2, &x3, (u64)swap);
    fe_cswap(&z2, &z3, (u64)swap);

    fe_invert(&z2, &z2);
    fe_mul(&x2, &x2, &z2);
    fe_tobytes(out, &x2);

    for (i = 0; i < 32; i++) {
        nonzero |= out[i];
    }

    return nonzero ? 0 : -1;   /* 全 0 = 低阶点，按 RFC 视为无效 */
}

int x25519_base(uint8_t out[32], const uint8_t scalar[32])
{
    uint8_t base[32];

    memset(base, 0, sizeof(base));
    base[0] = 9;

    return x25519(out, scalar, base);
}

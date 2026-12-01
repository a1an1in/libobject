/**
 * @file fe25519.c
 * @Synopsis  GF(2^255-19) 域运算（5 × 51-bit limb），X25519 与 Ed25519 共用
 */
#include <string.h>
#include <libobject/crypto/fe25519.h>

typedef unsigned long long u64;
typedef unsigned __int128  u128;

#define MASK51   0x7ffffffffffffULL
#define FE_P0X2  (0x7ffffffffffedULL * 2)
#define FE_PNX2  (0x7ffffffffffffULL * 2)

void fe25519_zero(fe25519 *h)
{
    memset(h, 0, sizeof(*h));
}

void fe25519_one(fe25519 *h)
{
    fe25519_zero(h);
    h->v[0] = 1;
}

void fe25519_copy(fe25519 *h, const fe25519 *f)
{
    memcpy(h, f, sizeof(*h));
}

/* 进位规范化：把 limb 收回到 < 2^51 + 小量（值 mod p 不变） */
static void fe25519_carry(fe25519 *h)
{
    u64 c;

    c = h->v[0] >> 51; h->v[0] &= MASK51; h->v[1] += c;
    c = h->v[1] >> 51; h->v[1] &= MASK51; h->v[2] += c;
    c = h->v[2] >> 51; h->v[2] &= MASK51; h->v[3] += c;
    c = h->v[3] >> 51; h->v[3] &= MASK51; h->v[4] += c;
    c = h->v[4] >> 51; h->v[4] &= MASK51;
    h->v[0] += 19 * c;
    c = h->v[0] >> 51; h->v[0] &= MASK51; h->v[1] += c;
}

/* h >= p ?（h 已 carry） */
static int fe25519_ge_p(const fe25519 *h)
{
    u64 borrow = 0;
    u64 v;
    int i;

    v = h->v[0] - 0x7ffffffffffedULL - borrow; borrow = (v >> 63) & 1;
    for (i = 1; i < 5; i++) {
        v = h->v[i] - MASK51 - borrow;
        borrow = (v >> 63) & 1;
    }

    return borrow == 0;
}

static void fe25519_sub_p(fe25519 *h)
{
    u64 borrow = 0;
    u64 v;

    v = h->v[0] - 0x7ffffffffffedULL; borrow = (v >> 63) & 1; h->v[0] = v & MASK51;
    v = h->v[1] - MASK51 - borrow; borrow = (v >> 63) & 1; h->v[1] = v & MASK51;
    v = h->v[2] - MASK51 - borrow; borrow = (v >> 63) & 1; h->v[2] = v & MASK51;
    v = h->v[3] - MASK51 - borrow; borrow = (v >> 63) & 1; h->v[3] = v & MASK51;
    v = h->v[4] - MASK51 - borrow; h->v[4] = v & MASK51;
}

/* 完全归约到 [0, p)：先 carry，再最多减 5 次 p */
static void fe25519_reduce(fe25519 *h)
{
    int i;

    fe25519_carry(h);
    for (i = 0; i < 5 && fe25519_ge_p(h); i++) {
        fe25519_sub_p(h);
    }
}

void fe25519_add(fe25519 *h, const fe25519 *f, const fe25519 *g)
{
    u64 v, carry = 0;
    int i;

    for (i = 0; i < 5; i++) {
        v = f->v[i] + g->v[i] + carry;
        h->v[i] = v & MASK51;
        carry = v >> 51;
    }
    h->v[0] += 19 * carry;
    fe25519_reduce(h);
}

void fe25519_sub(fe25519 *h, const fe25519 *f, const fe25519 *g)
{
    fe25519 nf = *f;
    fe25519 ng = *g;

    fe25519_reduce(&nf);
    fe25519_reduce(&ng);

    h->v[0] = nf.v[0] + FE_P0X2 - ng.v[0];
    h->v[1] = nf.v[1] + FE_PNX2 - ng.v[1];
    h->v[2] = nf.v[2] + FE_PNX2 - ng.v[2];
    h->v[3] = nf.v[3] + FE_PNX2 - ng.v[3];
    h->v[4] = nf.v[4] + FE_PNX2 - ng.v[4];

    fe25519_reduce(h);
}

void fe25519_mul(fe25519 *h, const fe25519 *f, const fe25519 *g)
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

void fe25519_sq(fe25519 *h, const fe25519 *f)
{
    fe25519_mul(h, f, f);
}

void fe25519_cswap(fe25519 *a, fe25519 *b, unsigned long long swap)
{
    u64 mask = (u64)0 - swap;
    int i;

    for (i = 0; i < 5; i++) {
        u64 x = (a->v[i] ^ b->v[i]) & mask;
        a->v[i] ^= x;
        b->v[i] ^= x;
    }
}

void fe25519_from_bytes(fe25519 *h, const uint8_t s[32])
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

void fe25519_to_bytes(uint8_t s[32], const fe25519 *h)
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

void fe25519_invert(fe25519 *out, const fe25519 *z)
{
    fe25519 t0, t1, t2, t3;
    int i;

    fe25519_sq(&t0, z);
    fe25519_sq(&t1, &t0);
    fe25519_sq(&t1, &t1);
    fe25519_mul(&t1, z, &t1);
    fe25519_mul(&t0, &t0, &t1);
    fe25519_sq(&t2, &t0);
    fe25519_mul(&t1, &t1, &t2);
    fe25519_sq(&t2, &t1);
    for (i = 1; i < 5; i++) fe25519_sq(&t2, &t2);
    fe25519_mul(&t1, &t2, &t1);
    fe25519_sq(&t2, &t1);
    for (i = 1; i < 10; i++) fe25519_sq(&t2, &t2);
    fe25519_mul(&t2, &t2, &t1);
    fe25519_sq(&t3, &t2);
    for (i = 1; i < 20; i++) fe25519_sq(&t3, &t3);
    fe25519_mul(&t2, &t3, &t2);
    fe25519_sq(&t2, &t2);
    for (i = 1; i < 10; i++) fe25519_sq(&t2, &t2);
    fe25519_mul(&t1, &t2, &t1);
    fe25519_sq(&t2, &t1);
    for (i = 1; i < 50; i++) fe25519_sq(&t2, &t2);
    fe25519_mul(&t2, &t2, &t1);
    fe25519_sq(&t3, &t2);
    for (i = 1; i < 100; i++) fe25519_sq(&t3, &t3);
    fe25519_mul(&t2, &t3, &t2);
    fe25519_sq(&t2, &t2);
    for (i = 1; i < 50; i++) fe25519_sq(&t2, &t2);
    fe25519_mul(&t1, &t2, &t1);
    fe25519_sq(&t1, &t1);
    for (i = 1; i < 5; i++) fe25519_sq(&t1, &t1);
    fe25519_mul(out, &t1, &t0);
}

/* z^(2^252 - 3) */
void fe25519_pow2523(fe25519 *out, const fe25519 *z)
{
    fe25519 t0, t1, t2;
    int i;

    fe25519_sq(&t0, z);                 /* 2 */
    fe25519_sq(&t1, &t0);               /* 4 */
    fe25519_sq(&t1, &t1);               /* 8 */
    fe25519_mul(&t1, z, &t1);           /* 9 */
    fe25519_mul(&t0, &t0, &t1);         /* 11 */
    fe25519_sq(&t0, &t0);               /* 22 */
    fe25519_mul(&t0, &t1, &t0);         /* 2^5 - 1 */
    fe25519_sq(&t1, &t0);
    for (i = 1; i < 5; i++) fe25519_sq(&t1, &t1);   /* 2^10 - 2^5 */
    fe25519_mul(&t0, &t1, &t0);         /* 2^10 - 1 */
    fe25519_sq(&t1, &t0);
    for (i = 1; i < 10; i++) fe25519_sq(&t1, &t1);  /* 2^20 - 2^10 */
    fe25519_mul(&t1, &t1, &t0);         /* 2^20 - 1 */
    fe25519_sq(&t2, &t1);
    for (i = 1; i < 20; i++) fe25519_sq(&t2, &t2);  /* 2^40 - 2^20 */
    fe25519_mul(&t1, &t2, &t1);         /* 2^40 - 1 */
    fe25519_sq(&t1, &t1);
    for (i = 1; i < 10; i++) fe25519_sq(&t1, &t1);  /* 2^50 - 2^10 */
    fe25519_mul(&t0, &t1, &t0);         /* 2^50 - 1 */
    fe25519_sq(&t1, &t0);
    for (i = 1; i < 50; i++) fe25519_sq(&t1, &t1);  /* 2^100 - 2^50 */
    fe25519_mul(&t1, &t1, &t0);         /* 2^100 - 1 */
    fe25519_sq(&t2, &t1);
    for (i = 1; i < 100; i++) fe25519_sq(&t2, &t2); /* 2^200 - 2^100 */
    fe25519_mul(&t1, &t2, &t1);         /* 2^200 - 1 */
    fe25519_sq(&t1, &t1);
    for (i = 1; i < 50; i++) fe25519_sq(&t1, &t1);  /* 2^250 - 2^50 */
    fe25519_mul(&t0, &t1, &t0);         /* 2^250 - 1 */
    fe25519_sq(&t0, &t0);               /* 2^251 - 2 */
    fe25519_sq(&t0, &t0);               /* 2^252 - 4 */
    fe25519_mul(out, &t0, z);           /* 2^252 - 3 */
}

int fe25519_is_nonzero(const fe25519 *f)
{
    uint8_t s[32];
    int i, nonzero = 0;

    fe25519_to_bytes(s, f);
    for (i = 0; i < 32; i++) {
        nonzero |= s[i];
    }

    return nonzero != 0;
}

int fe25519_is_negative(const fe25519 *f)
{
    uint8_t s[32];

    fe25519_to_bytes(s, f);

    return s[0] & 1;
}

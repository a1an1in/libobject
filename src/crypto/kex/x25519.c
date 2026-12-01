/**
 * @file x25519.c
 * @Synopsis  X25519（RFC 7748），基于共享的 Fe25519 域运算
 */
#include <string.h>
#include <libobject/crypto/x25519.h>
#include <libobject/crypto/fe25519.h>

/* a24 = (486662 - 2) / 4 = 121665 */
static void fe_a24(fe25519 *h)
{
    fe25519_zero(h);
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

    fe25519_from_bytes(&x1, point);
    fe25519_one(&x2);
    fe25519_zero(&z2);
    x3 = x1;
    fe25519_one(&z3);
    fe_a24(&a24);

    for (pos = 254; pos >= 0; pos--) {
        int bit = (e[pos >> 3] >> (pos & 7)) & 1;

        swap ^= bit;
        fe25519_cswap(&x2, &x3, (unsigned long long)swap);
        fe25519_cswap(&z2, &z3, (unsigned long long)swap);
        swap = bit;

        fe25519_add(&a, &x2, &z2);
        fe25519_sq(&aa, &a);
        fe25519_sub(&b, &x2, &z2);
        fe25519_sq(&bb, &b);
        fe25519_sub(&ee, &aa, &bb);
        fe25519_add(&c, &x3, &z3);
        fe25519_sub(&d, &x3, &z3);
        fe25519_mul(&da, &d, &a);
        fe25519_mul(&cb, &c, &b);
        fe25519_add(&t0, &da, &cb);
        fe25519_sq(&x3, &t0);
        fe25519_sub(&t1, &da, &cb);
        fe25519_sq(&t1, &t1);
        fe25519_mul(&z3, &x1, &t1);
        fe25519_mul(&x2, &aa, &bb);
        fe25519_mul(&t0, &a24, &ee);
        fe25519_add(&t0, &t0, &aa);
        fe25519_mul(&z2, &ee, &t0);
    }

    fe25519_cswap(&x2, &x3, (unsigned long long)swap);
    fe25519_cswap(&z2, &z3, (unsigned long long)swap);

    fe25519_invert(&z2, &z2);
    fe25519_mul(&x2, &x2, &z2);
    fe25519_to_bytes(out, &x2);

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

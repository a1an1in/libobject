#ifndef __LIBOBJECT_CRYPTO_FE25519_H__
#define __LIBOBJECT_CRYPTO_FE25519_H__

#include <libobject/basic_types.h>

/*
 * GF(2^255 - 19) 域运算（5 × 51-bit limb，小端 limb 序）。
 *
 * 供 X25519（Montgomery 曲线）与 Ed25519（twisted Edwards 曲线）共用。
 * 约定：
 *   - 输入/输出字节串均为 32 字节小端；
 *   - 结果不保证规范化（to_bytes 时才做完全进位与条件减 p）。
 */

typedef struct {
    unsigned long long v[5];
} fe25519;

void fe25519_zero(fe25519 *h);
void fe25519_one(fe25519 *h);
void fe25519_copy(fe25519 *h, const fe25519 *f);
void fe25519_from_bytes(fe25519 *h, const uint8_t s[32]);
void fe25519_to_bytes(uint8_t s[32], const fe25519 *h);

void fe25519_add(fe25519 *h, const fe25519 *f, const fe25519 *g);
void fe25519_sub(fe25519 *h, const fe25519 *f, const fe25519 *g);
void fe25519_mul(fe25519 *h, const fe25519 *f, const fe25519 *g);
void fe25519_sq(fe25519 *h, const fe25519 *f);
void fe25519_cswap(fe25519 *a, fe25519 *b, unsigned long long swap);

/* 1/f（f^(p-2)），f 为 0 时结果为 0 */
void fe25519_invert(fe25519 *out, const fe25519 *z);
/* z^(2^252 - 3)，Ed25519 解压时求平方根用 */
void fe25519_pow2523(fe25519 *out, const fe25519 *z);

/* 1 表示非零 */
int  fe25519_is_nonzero(const fe25519 *f);
/* 返回最低位（编码时的 x 符号位） */
int  fe25519_is_negative(const fe25519 *f);

#endif

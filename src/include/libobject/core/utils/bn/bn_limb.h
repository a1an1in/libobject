#ifndef __LIBOBJECT_BN_LIMB_H__
#define __LIBOBJECT_BN_LIMB_H__

#include <libobject/basic_types.h>

/*
 * bn_limb —— 大数的 limb（32-bit 字）核心算术层。
 *
 * 表示约定：
 *   - 数组元素类型 bn_limb_t（uint32_t），每个元素是 base-2^32 的一个"数位"；
 *   - **低位字在前**（little-endian word order），长度由调用方固定为 n；
 *   - 与协议/存储用的大端字节串之间通过 bn_limb_from_be / bn_limb_to_be 转换。
 *
 * 该层只做定长、无分配的算术，供 big_number.c 的对外接口使用；
 * 对外仍保留 bn_add/bn_sub/bn_mul 等大端字节串接口（见 big_number.h）。
 */

#define BN_LIMB_MAX_LIMBS 128          /* 4096-bit */

typedef uint32_t bn_limb_t;

void bn_limb_zero(bn_limb_t *a, int n);
void bn_limb_copy(bn_limb_t *dst, const bn_limb_t *src, int n);
int  bn_limb_is_zero(const bn_limb_t *a, int n);
int  bn_limb_cmp(const bn_limb_t *a, const bn_limb_t *b, int n);

/* 最高非零位的位置（0 表示空；值为 v 时返回 bits(v)，如 v=1 -> 1） */
int  bn_limb_bit_length(const bn_limb_t *a, int n);
/* 取第 bit 位（0 起，越界返回 0） */
int  bn_limb_bit(const bn_limb_t *a, int n, int bit);
/* 原地右移 bits 位（低位补 0） */
void bn_limb_shr(bn_limb_t *a, int n, int bits);

/* r = a + b；返回进位（0/1） */
int  bn_limb_add(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b, int n);
/* r = a - b（调用方保证 a >= b）；返回借位（0/1） */
int  bn_limb_sub(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b, int n);
/* r[2n] = a * b（学校乘法），r 由函数内部清零；r 不得与 a/b 重叠 */
void bn_limb_mul(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b, int n);

/* 大端字节串 <-> limb 数组：be_len 字节、n 个 limb（n >= (be_len+3)/4） */
void bn_limb_from_be(bn_limb_t *r, int n, const uint8_t *be, int be_len);
void bn_limb_to_be(uint8_t *be, int be_len, const bn_limb_t *a, int n);

/* -m[0]^(-1) mod 2^32（模数为奇数） */
uint32_t bn_limb_mont_n0inv(uint32_t m0);

/* Montgomery 乘法：r = a * b * R^(-1) mod m，R = 2^(32n)；
 * 要求 m 为奇数、a,b < m（结果落在 [0, m)）。 */
void bn_limb_mont_mul(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b,
                      const bn_limb_t *m, uint32_t n0inv, int n);

/* 计算 R^2 mod m（Montgomery 形式转换用）；r2 需 n+1 个元素容量；返回 1=成功 */
int bn_limb_mont_r2(bn_limb_t *r2, int n, const bn_limb_t *m);
#endif

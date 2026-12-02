#ifndef __LIBOBJECT_CRYPTO_DSA_H__
#define __LIBOBJECT_CRYPTO_DSA_H__

#include <libobject/basic_types.h>

/*
 * DSA 签名/验签（FIPS 186）。
 *
 *  - 域参数：p, q, g（大端字节串）
 *  - 公钥：y = g^x mod p
 *  - 私钥：x
 *  - 签名：r || s，r/s 各 q_len 字节，大端
 *  - 哈希：SHA-1 或 SHA-256，取最左边 q_len 字节
 *
 * 返回 1=成功，负值=失败。
 */

#define DSA_HASH_SHA1   1
#define DSA_HASH_SHA256 2

int dsa_sign(int hash_alg,
             const uint8_t *p, int p_len,
             const uint8_t *q, int q_len,
             const uint8_t *g, int g_len,
             const uint8_t *x, int x_len,
             const uint8_t *msg, int msg_len,
             uint8_t *sig, int *sig_len);

int dsa_verify(int hash_alg,
               const uint8_t *p, int p_len,
               const uint8_t *q, int q_len,
               const uint8_t *g, int g_len,
               const uint8_t *y, int y_len,
               const uint8_t *msg, int msg_len,
               const uint8_t *sig, int sig_len);

#endif

#ifndef __LIBOBJECT_CRYPTO_RSA_PKCS1_H__
#define __LIBOBJECT_CRYPTO_RSA_PKCS1_H__

#include <libobject/basic_types.h>

/*
 * RSA PKCS#1 v1.5（EMSA-PKCS1-v1_5）签名/验签。
 *
 * 用途：SSH 的 rsa-sha2-256 / rsa-sha2-512 主机密钥验签、公钥认证签名。
 * 接口使用大端字节串（与 bn_* / 协议格式一致）：
 *   n/e —— 公钥模数与指数；n/d —— 私钥模数与私钥指数。
 * 返回 1=成功，负值=失败。
 */

#define RSA_HASH_SHA256 1
#define RSA_HASH_SHA512 2

/* 校验：sig^e mod n 是否等于 EMSA-PKCS1-v1_5(msg) */
int rsa_pkcs1_verify(int hash_alg,
                     const uint8_t *n, int n_len,
                     const uint8_t *e, int e_len,
                     const uint8_t *msg, int msg_len,
                     const uint8_t *sig, int sig_len);

/* 签名：sig = EMSA-PKCS1-v1_5(msg)^d mod n，输出定长 n_len 字节 */
int rsa_pkcs1_sign(int hash_alg,
                   const uint8_t *n, int n_len,
                   const uint8_t *d, int d_len,
                   const uint8_t *msg, int msg_len,
                   uint8_t *sig, int *sig_len);

#endif

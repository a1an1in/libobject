#ifndef __LIBOBJECT_CRYPTO_ED25519_H__
#define __LIBOBJECT_CRYPTO_ED25519_H__

#include <libobject/basic_types.h>

/*
 * Ed25519 签名/验签（RFC 8032）。
 *
 * 私钥格式与 OpenSSH/ed25519 一致：64 字节 = seed(32) || public(32)。
 * 消息可以是任意二进制。返回 1=成功，负值=失败。
 */
int ed25519_pubkey_from_seed(uint8_t pub[32], const uint8_t seed[32]);
int ed25519_sign(const uint8_t priv[64], const uint8_t *msg, int msg_len,
                 uint8_t sig[64]);
int ed25519_verify(const uint8_t pub[32], const uint8_t *msg, int msg_len,
                   const uint8_t sig[64]);

#endif

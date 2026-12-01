#ifndef __LIBOBJECT_HMAC_H__
#define __LIBOBJECT_HMAC_H__

#include <libobject/basic_types.h>

/*
 * HMAC（RFC 2104）——SSH 传输层 MAC 用。
 * 首版只需要 SHA-256（hmac-sha2-256）；SHA-512 供后续 rsa-sha2-512 / hmac-sha2-512 使用。
 * 输出长度固定：sha256=32 字节、sha512=64 字节。
 */
int hmac_sha256(const uint8_t *key, int key_len,
                const uint8_t *data, int data_len,
                uint8_t out[32]);

int hmac_sha512(const uint8_t *key, int key_len,
                const uint8_t *data, int data_len,
                uint8_t out[64]);

#endif

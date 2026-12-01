#ifndef __LIBOBJECT_CRYPTO_X25519_H__
#define __LIBOBJECT_CRYPTO_X25519_H__

#include <libobject/basic_types.h>

#define X25519_KEY_SIZE 32

/*
 * X25519（RFC 7748）：curve25519-sha256 密钥交换的底层运算。
 *   out     = scalar * point（32 字节小端）
 *   scalar  会被 clamp（与 RFC 一致，调用方无需预处理）
 * 返回 0=成功；-1=参数错误或结果为全 0（低阶点，按 RFC 视为无效）。
 */
int x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);

/* 固定基点 u=9 的快速形式 */
int x25519_base(uint8_t out[32], const uint8_t scalar[32]);

#endif

#ifndef __LIBOBJECT_RNG_H__
#define __LIBOBJECT_RNG_H__

#include <libobject/basic_types.h>

/*
 * CSPRNG：用于密钥材料（SSH 的 KEX 私钥、IV 等）。
 * 实现：Linux/mac/Android 读 /dev/urandom；Windows 用 RtlGenRandom(advapi32)。
 * 说明：bn_rand / bn_prime 现已改用本 CSPRNG；密钥材料也可直接调用 rng_bytes。
 */
int rng_bytes(uint8_t *buf, int len);

#endif

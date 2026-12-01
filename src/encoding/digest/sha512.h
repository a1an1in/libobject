#ifndef __DIGEST_SHA512__
#define __DIGEST_SHA512__

#include <libobject/basic_types.h>

typedef struct {
    unsigned long long bytes_hi;   /* 已处理字节数高 64 位（实际用到极少） */
    unsigned long long bytes_lo;
    unsigned long long state[8];
    uint8_t            buffer[128];
} digest_sha512_t;

int digest_sha512_init(digest_sha512_t *ctx);
int digest_sha512_update(digest_sha512_t *ctx, const void *data, unsigned int size);
int digest_sha512_final(digest_sha512_t *ctx, uint8_t result[64]);

#endif

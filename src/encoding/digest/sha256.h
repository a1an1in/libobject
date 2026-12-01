#ifndef __DIGEST_SHA256__
#define __DIGEST_SHA256__

#include <libobject/basic_types.h>

typedef struct {
    unsigned long long bytes;      /* 已处理字节数（用于长度填充） */
    uint32_t state[8];
    uint8_t  buffer[64];
} digest_sha256_t;

int digest_sha256_init(digest_sha256_t *ctx);
int digest_sha256_update(digest_sha256_t *ctx, const void *data, unsigned int size);
int digest_sha256_final(digest_sha256_t *ctx, uint8_t result[32]);

#endif

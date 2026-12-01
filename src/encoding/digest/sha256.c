/**
 * @file sha256.c
 * @Synopsis  SHA-256（FIPS 180-4），流式接口，风格与 sha1.c 保持一致
 * @author alan lin
 * @version
 */
#include <string.h>
#include "sha256.h"

#define ROTR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define CH(x, y, z)  (((x) & (y)) ^ (~(x) & (z)))
#define MAJ(x, y, z) (((x) & (y)) ^ ((x) & (z)) ^ ((y) & (z)))
#define BSIG0(x)     (ROTR32(x, 2) ^ ROTR32(x, 13) ^ ROTR32(x, 22))
#define BSIG1(x)     (ROTR32(x, 6) ^ ROTR32(x, 11) ^ ROTR32(x, 25))
#define SSIG0(x)     (ROTR32(x, 7) ^ ROTR32(x, 18) ^ ((x) >> 3))
#define SSIG1(x)     (ROTR32(x, 17) ^ ROTR32(x, 19) ^ ((x) >> 10))

static const uint32_t sha256_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
    0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
    0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

/* 处理一个 64 字节块（不做长度计数，由调用方维护） */
static void __sha256_body(digest_sha256_t *ctx, const uint8_t *p)
{
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h, t1, t2;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
               ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        w[i] = SSIG1(w[i - 2]) + w[i - 7] + SSIG0(w[i - 15]) + w[i - 16];
    }

    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];

    for (i = 0; i < 64; i++) {
        t1 = h + BSIG1(e) + CH(e, f, g) + sha256_k[i] + w[i];
        t2 = BSIG0(a) + MAJ(a, b, c);
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

int digest_sha256_init(digest_sha256_t *ctx)
{
    static const uint32_t iv[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
    };

    memcpy(ctx->state, iv, sizeof(iv));
    ctx->bytes = 0;

    return 1;
}

int digest_sha256_update(digest_sha256_t *ctx, const void *data, unsigned int size)
{
    unsigned int used, free_len;
    const uint8_t *p = (const uint8_t *)data;

    used = (unsigned int)(ctx->bytes & 0x3f);
    ctx->bytes += size;

    if (used) {
        free_len = 64 - used;
        if (size < free_len) {
            memcpy(&ctx->buffer[used], p, size);
            return 1;
        }
        memcpy(&ctx->buffer[used], p, free_len);
        p += free_len;
        size -= free_len;
        __sha256_body(ctx, ctx->buffer);
    }

    while (size >= 64) {
        __sha256_body(ctx, p);
        p += 64;
        size -= 64;
    }

    if (size) {
        memcpy(ctx->buffer, p, size);
    }

    return 1;
}

int digest_sha256_final(digest_sha256_t *ctx, uint8_t result[32])
{
    unsigned int used = (unsigned int)(ctx->bytes & 0x3f);
    unsigned long long bits = ctx->bytes << 3;
    int i;

    ctx->buffer[used++] = 0x80;

    if (used > 56) {
        memset(&ctx->buffer[used], 0, 64 - used);
        __sha256_body(ctx, ctx->buffer);
        used = 0;
    }

    memset(&ctx->buffer[used], 0, 56 - used);
    for (i = 0; i < 8; i++) {
        ctx->buffer[56 + i] = (uint8_t)(bits >> (56 - i * 8));
    }
    __sha256_body(ctx, ctx->buffer);

    for (i = 0; i < 8; i++) {
        result[i * 4]     = (uint8_t)(ctx->state[i] >> 24);
        result[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        result[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        result[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }

    memset(ctx, 0, sizeof(*ctx));

    return 1;
}

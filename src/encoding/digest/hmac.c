/**
 * @file hmac.c
 * @Synopsis  HMAC-SHA256 / HMAC-SHA512（RFC 2104），SSH 传输层 MAC 用
 * @author alan lin
 * @version
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/encoding/Hmac.h>
#include "sha256.h"
#include "sha512.h"

typedef int (*hmac_dg_init)(void *ctx);
typedef int (*hmac_dg_update)(void *ctx, const void *data, unsigned int size);
typedef int (*hmac_dg_final)(void *ctx, uint8_t *out);

/*
 * 通用 HMAC：
 *   ctx      —— 摘要上下文（栈上，大小由调用方保证）
 *   block    —— 摘要分组长度（sha256=64，sha512=128）
 *   hash_len —— 摘要输出长度（sha256=32，sha512=64）
 *   key 超长时先 H(key)（RFC 2104 规定）。
 */
static int __hmac(void *ctx, int block, int hash_len,
                  hmac_dg_init init, hmac_dg_update update, hmac_dg_final final,
                  const uint8_t *key, int key_len,
                  const uint8_t *data, int data_len,
                  uint8_t *out)
{
    uint8_t k_ipad[128];
    uint8_t k_opad[128];
    uint8_t inner[64];
    uint8_t keyhash[64];
    const uint8_t *k = key;
    int klen = key_len;
    int i, ret;

    TRY {
        THROW_IF(key == NULL || out == NULL || block > (int)sizeof(k_ipad), -1);
        THROW_IF(data == NULL && data_len > 0, -1);
        if (klen > block) {
            EXEC(init(ctx));
            EXEC(update(ctx, key, (unsigned int)klen));
            EXEC(final(ctx, keyhash));
            k = keyhash;
            klen = hash_len;
        }

        memset(k_ipad, 0x36, block);
        memset(k_opad, 0x5c, block);
        for (i = 0; i < klen; i++) {
            k_ipad[i] ^= k[i];
            k_opad[i] ^= k[i];
        }

        /* inner = H(k_ipad || data) */
        EXEC(init(ctx));
        EXEC(update(ctx, k_ipad, (unsigned int)block));
        if (data_len > 0) {
            EXEC(update(ctx, data, (unsigned int)data_len));
        }
        EXEC(final(ctx, inner));

        /* out = H(k_opad || inner) */
        EXEC(init(ctx));
        EXEC(update(ctx, k_opad, (unsigned int)block));
        EXEC(update(ctx, inner, (unsigned int)hash_len));
        EXEC(final(ctx, out));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "hmac failed, key_len:%d data_len:%d", key_len, data_len);
    }

    return ret;
}

int hmac_sha256(const uint8_t *key, int key_len,
                const uint8_t *data, int data_len,
                uint8_t out[32])
{
    digest_sha256_t ctx;

    return __hmac(&ctx, 64, 32,
                  (hmac_dg_init)digest_sha256_init,
                  (hmac_dg_update)digest_sha256_update,
                  (hmac_dg_final)digest_sha256_final,
                  key, key_len, data, data_len, out);
}

int hmac_sha512(const uint8_t *key, int key_len,
                const uint8_t *data, int data_len,
                uint8_t out[64])
{
    digest_sha512_t ctx;

    return __hmac(&ctx, 128, 64,
                  (hmac_dg_init)digest_sha512_init,
                  (hmac_dg_update)digest_sha512_update,
                  (hmac_dg_final)digest_sha512_final,
                  key, key_len, data, data_len, out);
}

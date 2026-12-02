/**
 * @file kex_crypto.c
 * @Synopsis  SSH curve25519-sha256 的 exchange hash / KDF / 共享密钥
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_kex_crypto.h>
#include <libobject/net/ssh/ssh_wire.h>
#include <libobject/crypto/x25519.h>
#include <libobject/core/utils/random/rng.h>
#include <libobject/encoding/Digest_Sha256.h>

static int ssh_kex_crypto_sha256_init(Digest **out)
{
    allocator_t *allocator = allocator_get_default_instance();

    *out = object_new(allocator, "Digest_Sha256", NULL);
    if (*out == NULL) {
        return -1;
    }

    return (*out)->init(*out);
}

static int ssh_kex_crypto_sha256_final(Digest *d, uint8_t out[32])
{
    return d->final(d, out, 32);
}

/* 按 SSH string 编码（uint32 长度 + 数据）流式更新摘要，避免定长缓冲 */
static int ssh_kex_crypto_digest_string(Digest *d, const uint8_t *s, int len)
{
    uint8_t hdr[4];
    int off = 0;

    if (len < 0 || (s == NULL && len > 0)) {
        return -1;
    }
    if (ssh_wire_put_u32(hdr, sizeof(hdr), &off, (uint32_t)len) < 0) {
        return -1;
    }
    return d->update(d, hdr, 4) < 0 ? -1 :
           (len == 0 ? 1 : d->update(d, s, (unsigned int)len));
}

int ssh_kex_crypto_hash_sha256(const char *v_c, const char *v_s,
                        const uint8_t *i_c, int i_c_len,
                        const uint8_t *i_s, int i_s_len,
                        const uint8_t *k_s, int k_s_len,
                        const uint8_t *q_c, int q_c_len,
                        const uint8_t *q_s, int q_s_len,
                        const uint8_t *k_mpint, int k_mpint_len,
                        uint8_t out[32])
{
    Digest *d = NULL;
    int ret = 0;

    TRY {
        THROW_IF(v_c == NULL || v_s == NULL || out == NULL, -1);
        THROW_IF(k_mpint == NULL || k_mpint_len <= 0, -1);

        EXEC(ssh_kex_crypto_sha256_init(&d));

        EXEC(ssh_kex_crypto_digest_string(d, (const uint8_t *)v_c, (int)strlen(v_c)));
        EXEC(ssh_kex_crypto_digest_string(d, (const uint8_t *)v_s, (int)strlen(v_s)));
        EXEC(ssh_kex_crypto_digest_string(d, i_c, i_c_len));
        EXEC(ssh_kex_crypto_digest_string(d, i_s, i_s_len));
        EXEC(ssh_kex_crypto_digest_string(d, k_s, k_s_len));
        EXEC(ssh_kex_crypto_digest_string(d, q_c, q_c_len));
        EXEC(ssh_kex_crypto_digest_string(d, q_s, q_s_len));

        /* K 是已编码的 mpint，直接拼接 */
        EXEC(d->update(d, k_mpint, (unsigned int)k_mpint_len));

        EXEC(ssh_kex_crypto_sha256_final(d, out));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kex_crypto_hash_sha256 failed");
    } FINALLY {
        object_destroy(d);
    }

    return ret;
}

int ssh_kex_crypto_derive_sha256(const uint8_t *k_mpint, int k_mpint_len,
                          const uint8_t *h, int h_len,
                          const uint8_t session_id[32],
                          uint8_t letter,
                          uint8_t *out, int out_len)
{
    uint8_t block[32];
    uint8_t prev[32 * 8];
    int prev_len = 0;
    int copied = 0, first = 1;
    Digest *d = NULL;
    int ret = 0;

    TRY {
        THROW_IF(k_mpint == NULL || k_mpint_len <= 0 || out == NULL, -1);
        THROW_IF(h == NULL || h_len <= 0 || session_id == NULL, -1);
        THROW_IF(out_len <= 0 || out_len > (int)sizeof(prev), -1);

        while (copied < out_len) {
            EXEC(ssh_kex_crypto_sha256_init(&d));
            EXEC(d->update(d, k_mpint, (unsigned int)k_mpint_len));
            EXEC(d->update(d, h, (unsigned int)h_len));

            if (first) {
                EXEC(d->update(d, &letter, 1));
                EXEC(d->update(d, session_id, 32));
                first = 0;
            } else {
                EXEC(d->update(d, prev, (unsigned int)prev_len));
            }

            EXEC(ssh_kex_crypto_sha256_final(d, block));
            object_destroy(d);
            d = NULL;

            memcpy(prev + prev_len, block, 32);
            prev_len += 32;

            memcpy(out + copied, block,
                   (size_t)((out_len - copied < 32) ? (out_len - copied) : 32));
            copied += 32;
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kex_crypto_derive_sha256 failed");
    } FINALLY {
        object_destroy(d);
    }

    return ret;
}

int ssh_kex_crypto_curve25519_keypair(uint8_t priv[32], uint8_t pub[32])
{
    int ret = 0;

    TRY {
        THROW_IF(priv == NULL || pub == NULL, -1);
        EXEC(rng_bytes(priv, 32));
        EXEC(x25519_base(pub, priv));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kex_crypto_curve25519_keypair failed");
    }

    return ret;
}

int ssh_kex_crypto_curve25519_shared_mpint(const uint8_t priv[32],
                                const uint8_t peer_pub[32],
                                uint8_t *out_mpint, int cap, int *out_len)
{
    uint8_t shared[32];
    int off = 0;
    int ret = 0;

    TRY {
        THROW_IF(priv == NULL || peer_pub == NULL ||
                 out_mpint == NULL || out_len == NULL, -1);

        EXEC(x25519(shared, priv, peer_pub));

        /*
         * RFC 8731 §3.1：X25519 输出的 32 字节按“网络字节序（大端）”
         * 解释为整数 K，再编码为 mpint——不做字节反转。
         */
        EXEC(ssh_wire_put_mpint(out_mpint, cap, &off, shared, 32));
        *out_len = off;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kex_crypto_curve25519_shared_mpint failed");
    }

    return ret;
}

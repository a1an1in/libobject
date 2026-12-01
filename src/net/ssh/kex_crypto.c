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

static int __sha256_init(Digest **out)
{
    allocator_t *allocator = allocator_get_default_instance();

    *out = object_new(allocator, "Digest_Sha256", NULL);
    if (*out == NULL) {
        return -1;
    }

    return (*out)->init(*out);
}

static int __sha256_final(Digest *d, uint8_t out[32])
{
    return d->final(d, out, 32);
}

int ssh_kex_hash_sha256(const char *v_c, const char *v_s,
                        const uint8_t *i_c, int i_c_len,
                        const uint8_t *i_s, int i_s_len,
                        const uint8_t *k_s, int k_s_len,
                        const uint8_t *q_c, int q_c_len,
                        const uint8_t *q_s, int q_s_len,
                        const uint8_t *k_mpint, int k_mpint_len,
                        uint8_t out[32])
{
    uint8_t buf[256];
    Digest *d = NULL;
    int off, ret = 0;

    TRY {
        THROW_IF(v_c == NULL || v_s == NULL || out == NULL, -1);
        THROW_IF(k_mpint == NULL || k_mpint_len <= 0, -1);

        EXEC(__sha256_init(&d));

        off = 0;
        EXEC(ssh_wire_put_cstring(buf, sizeof(buf), &off, v_c));
        EXEC(d->update(d, buf, (unsigned int)off));

        off = 0;
        EXEC(ssh_wire_put_cstring(buf, sizeof(buf), &off, v_s));
        EXEC(d->update(d, buf, (unsigned int)off));

        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off, i_c, i_c_len));
        EXEC(d->update(d, buf, (unsigned int)off));

        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off, i_s, i_s_len));
        EXEC(d->update(d, buf, (unsigned int)off));

        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off, k_s, k_s_len));
        EXEC(d->update(d, buf, (unsigned int)off));

        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off, q_c, q_c_len));
        EXEC(d->update(d, buf, (unsigned int)off));

        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off, q_s, q_s_len));
        EXEC(d->update(d, buf, (unsigned int)off));

        /* K 是已编码的 mpint，直接拼接 */
        EXEC(d->update(d, k_mpint, (unsigned int)k_mpint_len));

        EXEC(__sha256_final(d, out));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kex_hash_sha256 failed");
    } FINALLY {
        object_destroy(d);
    }

    return ret;
}

int ssh_kex_derive_sha256(const uint8_t *k_mpint, int k_mpint_len,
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
            EXEC(__sha256_init(&d));
            EXEC(d->update(d, k_mpint, (unsigned int)k_mpint_len));
            EXEC(d->update(d, h, (unsigned int)h_len));

            if (first) {
                EXEC(d->update(d, &letter, 1));
                EXEC(d->update(d, session_id, 32));
                first = 0;
            } else {
                EXEC(d->update(d, prev, (unsigned int)prev_len));
            }

            EXEC(__sha256_final(d, block));
            object_destroy(d);
            d = NULL;

            memcpy(prev + prev_len, block, 32);
            prev_len += 32;

            memcpy(out + copied, block,
                   (size_t)((out_len - copied < 32) ? (out_len - copied) : 32));
            copied += 32;
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kex_derive_sha256 failed");
    } FINALLY {
        object_destroy(d);
    }

    return ret;
}

int ssh_curve25519_keypair(uint8_t priv[32], uint8_t pub[32])
{
    int ret = 0;

    TRY {
        THROW_IF(priv == NULL || pub == NULL, -1);
        EXEC(rng_bytes(priv, 32));
        EXEC(x25519_base(pub, priv));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_curve25519_keypair failed");
    }

    return ret;
}

int ssh_curve25519_shared_mpint(const uint8_t priv[32],
                                const uint8_t peer_pub[32],
                                uint8_t *out_mpint, int cap, int *out_len)
{
    uint8_t shared_le[32];
    uint8_t shared_be[32];
    int off = 0, i;
    int ret = 0;

    TRY {
        THROW_IF(priv == NULL || peer_pub == NULL ||
                 out_mpint == NULL || out_len == NULL, -1);

        EXEC(x25519(shared_le, priv, peer_pub));

        /* X25519 输出为小端，mpint 用大端 */
        for (i = 0; i < 32; i++) {
            shared_be[i] = shared_le[31 - i];
        }

        EXEC(ssh_wire_put_mpint(out_mpint, cap, &off, shared_be, 32));
        *out_len = off;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_curve25519_shared_mpint failed");
    }

    return ret;
}

/**
 * @file rsa_pkcs1.c
 * @Synopsis  RSA PKCS#1 v1.5 签名/验签（复用 bn_mod_exp 与 Digest 类）
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/crypto/rsa_pkcs1.h>
#include <libobject/core/utils/bn/big_number.h>
#include <libobject/encoding/Digest_Sha256.h>
#include <libobject/encoding/Digest_Sha512.h>

#define RSA_MAX_BYTES 512          /* 4096-bit */

/* DigestInfo 的 DER 前缀（RFC 8017 / RFC 4055） */
static const uint8_t __der_sha256[] = {
    0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01,
    0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20
};

static const uint8_t __der_sha512[] = {
    0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01,
    0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40
};

static int __hash_msg(int hash_alg, const uint8_t *msg, int msg_len,
                      uint8_t *out, int *out_len)
{
    allocator_t *allocator = allocator_get_default_instance();
    Digest *digest = NULL;
    int ret = 0;

    TRY {
        THROW_IF(msg == NULL && msg_len > 0, -1);

        if (hash_alg == RSA_HASH_SHA256) {
            digest = object_new(allocator, "Digest_Sha256", NULL);
            *out_len = 32;
        } else if (hash_alg == RSA_HASH_SHA512) {
            digest = object_new(allocator, "Digest_Sha512", NULL);
            *out_len = 64;
        } else {
            THROW(-1);
        }
        THROW_IF(digest == NULL, -1);

        EXEC(digest->init(digest));
        if (msg_len > 0) {
            EXEC(digest->update(digest, msg, (unsigned int)msg_len));
        }
        EXEC(digest->final(digest, out, (unsigned int)*out_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "rsa hash failed, alg:%d", hash_alg);
    } FINALLY {
        object_destroy(digest);
    }

    return ret;
}

/* EM = 0x00 || 0x01 || PS(0xff...) || 0x00 || DigestInfo || H */
static int __emsa_build(int hash_alg, const uint8_t *hash, int hash_len,
                        uint8_t *em, int em_len)
{
    const uint8_t *der;
    int der_len, t_len, ps_len;

    if (hash_alg == RSA_HASH_SHA256) {
        der = __der_sha256;
        der_len = (int)sizeof(__der_sha256);
    } else if (hash_alg == RSA_HASH_SHA512) {
        der = __der_sha512;
        der_len = (int)sizeof(__der_sha512);
    } else {
        return -1;
    }

    t_len = der_len + hash_len;          /* DigestInfo 整体长度 */
    if (em_len < t_len + 11) {           /* PS 至少 8 字节 */
        return -1;
    }
    ps_len = em_len - t_len - 3;

    em[0] = 0x00;
    em[1] = 0x01;
    memset(em + 2, 0xff, (size_t)ps_len);
    em[2 + ps_len] = 0x00;
    memcpy(em + 3 + ps_len, der, (size_t)der_len);
    memcpy(em + 3 + ps_len + der_len, hash, (size_t)hash_len);

    return 1;
}

int rsa_pkcs1_verify(int hash_alg,
                     const uint8_t *n, int n_len,
                     const uint8_t *e, int e_len,
                     const uint8_t *msg, int msg_len,
                     const uint8_t *sig, int sig_len)
{
    uint8_t hash[64];
    uint8_t em[RSA_MAX_BYTES];
    uint8_t expect[RSA_MAX_BYTES];
    int hash_len = 0, em_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(n == NULL || e == NULL || sig == NULL, -1);
        THROW_IF(n_len <= 0 || n_len > RSA_MAX_BYTES, -1);
        THROW_IF(sig_len != n_len, -1);

        EXEC(__hash_msg(hash_alg, msg, msg_len, hash, &hash_len));
        EXEC(__emsa_build(hash_alg, hash, hash_len, expect, n_len));

        /* em = sig^e mod n（sig 必须 < n，由 bn_mod_exp 校验） */
        EXEC(bn_mod_exp(em, sizeof(em), &em_len,
                        (uint8_t *)sig, sig_len,
                        (uint8_t *)e, e_len,
                        (uint8_t *)n, n_len));
        THROW_IF(em_len != n_len, -1);
        THROW_IF(memcmp(em, expect, (size_t)n_len) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "rsa_pkcs1_verify failed, alg:%d n_len:%d", hash_alg, n_len);
    }

    return ret;
}

int rsa_pkcs1_sign(int hash_alg,
                   const uint8_t *n, int n_len,
                   const uint8_t *d, int d_len,
                   const uint8_t *msg, int msg_len,
                   uint8_t *sig, int *sig_len)
{
    uint8_t hash[64];
    uint8_t em[RSA_MAX_BYTES];
    int hash_len = 0, em_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(n == NULL || d == NULL || sig == NULL || sig_len == NULL, -1);
        THROW_IF(n_len <= 0 || n_len > RSA_MAX_BYTES, -1);
        THROW_IF(*sig_len < n_len, -1);

        EXEC(__hash_msg(hash_alg, msg, msg_len, hash, &hash_len));
        EXEC(__emsa_build(hash_alg, hash, hash_len, em, n_len));

        EXEC(bn_mod_exp(sig, *sig_len, &em_len,
                        em, n_len,
                        (uint8_t *)d, d_len,
                        (uint8_t *)n, n_len));
        THROW_IF(em_len != n_len, -1);
        *sig_len = n_len;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "rsa_pkcs1_sign failed, alg:%d n_len:%d", hash_alg, n_len);
    }

    return ret;
}

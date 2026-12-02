/**
 * @file hostkey.c
 * @Synopsis  SSH 主机密钥/签名 blob 解析与 KEX 验签
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_hostkey.h>
#include <libobject/net/ssh/ssh_wire.h>

int ssh_hostkey_decode(const uint8_t *blob, int blob_len,
                       sign_key_t *key, char *alg, int alg_cap)
{
    const uint8_t *s;
    int s_len, off = 0;
    int ret = 0;

    TRY {
        THROW_IF(blob == NULL || key == NULL || alg == NULL || alg_cap <= 0, -1);
        memset(key, 0, sizeof(*key));

        EXEC(ssh_wire_get_string(blob, blob_len, &off, &s, &s_len));
        THROW_IF(s_len <= 0 || s_len + 1 > alg_cap, -1);
        memcpy(alg, s, (size_t)s_len);
        alg[s_len] = '\0';

        if (!strcmp(alg, "ssh-ed25519")) {
            EXEC(ssh_wire_get_string(blob, blob_len, &off, &s, &s_len));
            THROW_IF(s_len != 32, -1);
            key->type = SIGN_KEY_ED25519_PUBLIC;
            key->pub = s;
            key->pub_len = 32;
        } else if (!strcmp(alg, "ssh-rsa")) {
            EXEC(ssh_wire_get_mpint(blob, blob_len, &off, &s, &s_len));
            key->e = s;
            key->e_len = s_len;
            EXEC(ssh_wire_get_mpint(blob, blob_len, &off, &s, &s_len));
            key->n = s;
            key->n_len = s_len;
            key->type = SIGN_KEY_RSA_PUBLIC;
            THROW_IF(key->e_len <= 0 || key->n_len <= 0, -1);
        } else {
            dbg_str(DBG_ERROR, "ssh: unsupported host key type '%s'", alg);
            THROW(-1);
        }

        THROW_IF(off != blob_len, -1);
    } CATCH (ret) {
    }

    return ret;
}

int ssh_hostkey_signature_decode(const uint8_t *blob, int len,
                         char *alg, int alg_cap,
                         const uint8_t **sig, int *sig_len)
{
    const uint8_t *s;
    int s_len, off = 0;
    int ret = 0;

    TRY {
        THROW_IF(blob == NULL || alg == NULL || sig == NULL || sig_len == NULL, -1);

        EXEC(ssh_wire_get_string(blob, len, &off, &s, &s_len));
        THROW_IF(s_len <= 0 || s_len + 1 > alg_cap, -1);
        memcpy(alg, s, (size_t)s_len);
        alg[s_len] = '\0';

        EXEC(ssh_wire_get_string(blob, len, &off, sig, sig_len));
        THROW_IF(*sig_len <= 0, -1);
        THROW_IF(off != len, -1);
    } CATCH (ret) {
    }

    return ret;
}

int ssh_hostkey_verify(const uint8_t *k_s, int k_s_len,
                       const uint8_t *sig_blob, int sig_blob_len,
                       const uint8_t *h, int h_len)
{
    allocator_t *allocator = allocator_get_default_instance();
    sign_key_t key;
    char key_alg[64] = {0}, sig_alg[64] = {0};
    const char *sign_alg = NULL;
    const uint8_t *sig = NULL;
    int sig_len = 0;
    Sign *sign = NULL;
    int ret = 0;

    TRY {
        THROW_IF(k_s == NULL || sig_blob == NULL || h == NULL || h_len <= 0, -1);

        EXEC(ssh_hostkey_decode(k_s, k_s_len, &key, key_alg, sizeof(key_alg)));
        EXEC(ssh_hostkey_signature_decode(sig_blob, sig_blob_len, sig_alg,
                                  sizeof(sig_alg), &sig, &sig_len));

        if (!strcmp(sig_alg, "ssh-ed25519")) {
            sign_alg = "ed25519";
            THROW_IF(key.type != SIGN_KEY_ED25519_PUBLIC, -1);
        } else if (!strcmp(sig_alg, "rsa-sha2-256")) {
            sign_alg = "rsa-sha256";
            THROW_IF(key.type != SIGN_KEY_RSA_PUBLIC, -1);
        } else if (!strcmp(sig_alg, "rsa-sha2-512")) {
            sign_alg = "rsa-sha512";
            THROW_IF(key.type != SIGN_KEY_RSA_PUBLIC, -1);
        } else {
            /* 不支持 ssh-rsa（SHA-1）等旧算法 */
            dbg_str(DBG_ERROR, "ssh: unsupported signature alg '%s'", sig_alg);
            THROW(-1);
        }

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, (char *)sign_alg));
        EXEC(sign->verify(sign, &key, h, h_len, sig, sig_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh hostkey verify failed (key '%s', sig '%s')",
                key_alg, sig_alg);
    } FINALLY {
        object_destroy(sign);
    }

    return ret;
}

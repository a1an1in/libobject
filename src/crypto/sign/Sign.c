/**
 * @file Sign.c
 * @Synopsis  签名/验签统一门面（Obj 类），按 alg 分派到 rsa_pkcs1 / ed25519
 */
#include <string.h>
#include <libobject/crypto/Sign.h>
#include <libobject/crypto/rsa_pkcs1.h>
#include <libobject/crypto/ed25519.h>
#include <libobject/crypto/dsa.h>

static int __construct(Sign *sign, char *init_str)
{
    sign->alg = SIGN_ALG_NONE;

    return 0;
}

static int __deconstruct(Sign *sign)
{
    return 0;
}

static int __set_alg(Sign *sign, char *name)
{
    if (name == NULL) {
        return -1;
    }

    if (!strcmp(name, "rsa-sha256")) {
        sign->alg = SIGN_ALG_RSA_SHA256;
    } else if (!strcmp(name, "rsa-sha512")) {
        sign->alg = SIGN_ALG_RSA_SHA512;
    } else if (!strcmp(name, "ed25519")) {
        sign->alg = SIGN_ALG_ED25519;
    } else if (!strcmp(name, "dsa-sha1")) {
        sign->alg = SIGN_ALG_DSA_SHA1;
    } else if (!strcmp(name, "dsa-sha256")) {
        sign->alg = SIGN_ALG_DSA_SHA256;
    } else {
        dbg_str(DBG_ERROR, "Sign: unknown alg '%s'", name);
        return -1;
    }

    return 1;
}

static int __rsa_hash_alg(Sign *sign)
{
    if (sign->alg == SIGN_ALG_RSA_SHA256) {
        return RSA_HASH_SHA256;
    }
    if (sign->alg == SIGN_ALG_RSA_SHA512) {
        return RSA_HASH_SHA512;
    }

    return 0;
}

static int __verify(Sign *sign, const sign_key_t *key,
                    const uint8_t *msg, int msg_len,
                    const uint8_t *sig, int sig_len)
{
    int ret = 0;

    TRY {
        THROW_IF(sign == NULL || key == NULL || sig == NULL, -1);
        THROW_IF(msg == NULL && msg_len > 0, -1);

        switch (sign->alg) {
        case SIGN_ALG_RSA_SHA256:
        case SIGN_ALG_RSA_SHA512:
            THROW_IF(key->type != SIGN_KEY_RSA_PUBLIC, -1);
            EXEC(rsa_pkcs1_verify(__rsa_hash_alg(sign),
                                  key->n, key->n_len, key->e, key->e_len,
                                  msg, msg_len, sig, sig_len));
            break;

        case SIGN_ALG_ED25519:
            THROW_IF(key->type != SIGN_KEY_ED25519_PUBLIC, -1);
            THROW_IF(key->pub == NULL || key->pub_len != 32, -1);
            THROW_IF(sig_len != 64, -1);
            EXEC(ed25519_verify(key->pub, msg, msg_len, sig));
            break;

        case SIGN_ALG_DSA_SHA1:
        case SIGN_ALG_DSA_SHA256:
            THROW_IF(key->type != SIGN_KEY_DSA_PUBLIC, -1);
            EXEC(dsa_verify(sign->alg == SIGN_ALG_DSA_SHA1 ?
                            DSA_HASH_SHA1 : DSA_HASH_SHA256,
                            key->p, key->p_len,
                            key->q, key->q_len,
                            key->g, key->g_len,
                            key->y, key->y_len,
                            msg, msg_len, sig, sig_len));
            break;

        default:
            THROW(-1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "Sign verify failed, alg:%d", sign ? sign->alg : -1);
    }

    return ret;
}

static int __sign(Sign *sign, const sign_key_t *key,
                  const uint8_t *msg, int msg_len,
                  uint8_t *sig, int *sig_len)
{
    int ret = 0;

    TRY {
        THROW_IF(sign == NULL || key == NULL || sig == NULL || sig_len == NULL, -1);
        THROW_IF(msg == NULL && msg_len > 0, -1);

        switch (sign->alg) {
        case SIGN_ALG_RSA_SHA256:
        case SIGN_ALG_RSA_SHA512:
            THROW_IF(key->type != SIGN_KEY_RSA_PRIVATE, -1);
            EXEC(rsa_pkcs1_sign(__rsa_hash_alg(sign),
                                key->n, key->n_len, key->d, key->d_len,
                                msg, msg_len, sig, sig_len));
            break;

        case SIGN_ALG_ED25519:
            THROW_IF(key->type != SIGN_KEY_ED25519_PRIVATE, -1);
            THROW_IF(key->priv == NULL || key->priv_len != 64, -1);
            THROW_IF(*sig_len < 64, -1);
            EXEC(ed25519_sign(key->priv, msg, msg_len, sig));
            *sig_len = 64;
            break;

        case SIGN_ALG_DSA_SHA1:
        case SIGN_ALG_DSA_SHA256:
            THROW_IF(key->type != SIGN_KEY_DSA_PRIVATE, -1);
            EXEC(dsa_sign(sign->alg == SIGN_ALG_DSA_SHA1 ?
                          DSA_HASH_SHA1 : DSA_HASH_SHA256,
                          key->p, key->p_len,
                          key->q, key->q_len,
                          key->g, key->g_len,
                          key->x, key->x_len,
                          msg, msg_len, sig, sig_len));
            break;

        default:
            THROW(-1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "Sign sign failed, alg:%d", sign ? sign->alg : -1);
    }

    return ret;
}

static class_info_entry_t sign_class_info[] = {
    Init_Obj___Entry(0, Obj, parent),
    Init_Nfunc_Entry(1, Sign, construct, __construct),
    Init_Nfunc_Entry(2, Sign, deconstruct, __deconstruct),
    Init_Vfunc_Entry(3, Sign, set, NULL),
    Init_Vfunc_Entry(4, Sign, get, NULL),
    Init_Vfunc_Entry(5, Sign, set_alg, __set_alg),
    Init_Vfunc_Entry(6, Sign, verify, __verify),
    Init_Vfunc_Entry(7, Sign, sign, __sign),
    Init_End___Entry(8, Sign),
};
REGISTER_CLASS(Sign, sign_class_info);

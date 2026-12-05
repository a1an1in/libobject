/**
 * @file test_sign_dsa.c
 * @Synopsis  Sign 门面 DSA 签名/验签（OpenSSL 生成的 1024/224 域参数）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/crypto/Sign.h>
#include <libobject/encoding/hex.h>
#include "../test_log.h"

#define DSA_P_HEX \
    "824fe1ef72dd6f88b45a62ac0a8426aeef57d666ce712aab0d38b5d48748dfc2a" \
    "b69a1909d812ef179dc60100325d937ec631e33b151311b486c8098cd759406c" \
    "758bb9062bab5796d7238bd1a96bf48dbd15f6ba8e6ba60cbd228abad83ad88e" \
    "b67db615d46f578ee2070a3dfe6e1be2be3aca8a31229d6e84660a6296e11e7"

#define DSA_Q_HEX \
    "f8a6ea2b8a641a0def9e6b39940ddb34d84deeac647dba685def1cbd"

#define DSA_G_HEX \
    "6100bb2bcb94ac441d6649c156456ec3a5e091bc74d8d90fe0325ae61e885210" \
    "d16e5c862a2e36df917c0b4de6184f4dc0293ac555f3b552be4f1952a55c865" \
    "ceafb84edbbe6f927be3e6e376e663ccd89f4e53dfdf5dbd6152e16d96945f51" \
    "27c041af2f5aee2a5d821820f3b05f7ba3c9d2929623ab94ca46b82226b3bac2b"

#define DSA_Y_HEX \
    "35364d8eb6f03947ebd4491a51c810b60479b4d5444a7a634afa99680695efb3" \
    "d52a7db80af1a21db55c18050923fb4cd3a9d85027325d30ec2f7fdb64ec678a" \
    "8fe1fac7062367a1d1b671912506386fc4fc7a57fcdfc5a7ce08c13eb971c798" \
    "810d26f696009f16aaa57e95fd2789a3a927f851f4786566df833e6293203e86"

#define DSA_X_HEX \
    "3779601475a13ebbb3ae13d3f93d2b80efeb5817ee41b3330443cea4"

#define DSA_Q_LEN 28

static int test_sign_dsa(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    Sign *sign = NULL;
    sign_key_t priv, pub;
    uint8_t p[256], q[64], g[256], y[256], x[64];
    uint8_t sig[128];
    const char *msg = "libobject dsa test message";
    int sig_len = sizeof(sig);
    int ret = 0;

    TRY {
        test_log_disable_errors();
        THROW_IF(hex_decode(DSA_P_HEX, p, sizeof(p)) != 128, -1);
        THROW_IF(hex_decode(DSA_Q_HEX, q, sizeof(q)) != DSA_Q_LEN, -1);
        THROW_IF(hex_decode(DSA_G_HEX, g, sizeof(g)) != 128, -1);
        THROW_IF(hex_decode(DSA_Y_HEX, y, sizeof(y)) != 128, -1);
        THROW_IF(hex_decode(DSA_X_HEX, x, sizeof(x)) != DSA_Q_LEN, -1);

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, "dsa-sha256"));

        memset(&priv, 0, sizeof(priv));
        priv.type = SIGN_KEY_DSA_PRIVATE;
        priv.p = p;
        priv.p_len = 128;
        priv.q = q;
        priv.q_len = DSA_Q_LEN;
        priv.g = g;
        priv.g_len = 128;
        priv.x = x;
        priv.x_len = DSA_Q_LEN;

        EXEC(sign->sign(sign, &priv, (const uint8_t *)msg,
                        (int)strlen(msg), sig, &sig_len));
        THROW_IF(sig_len != 2 * DSA_Q_LEN, -1);

        memset(&pub, 0, sizeof(pub));
        pub.type = SIGN_KEY_DSA_PUBLIC;
        pub.p = p;
        pub.p_len = 128;
        pub.q = q;
        pub.q_len = DSA_Q_LEN;
        pub.g = g;
        pub.g_len = 128;
        pub.y = y;
        pub.y_len = 128;

        EXEC(sign->verify(sign, &pub, (const uint8_t *)msg,
                          (int)strlen(msg), sig, sig_len));

        /* 篡改消息/签名必须失败 */
        THROW_IF(sign->verify(sign, &pub, (const uint8_t *)msg,
                              (int)strlen(msg) - 1, sig, sig_len) > 0, -1);
        sig[0] ^= 0x01;
        THROW_IF(sign->verify(sign, &pub, (const uint8_t *)msg,
                              (int)strlen(msg), sig, sig_len) > 0, -1);
        sig[0] ^= 0x01;

        /* 用私钥验签必须失败 */
        THROW_IF(sign->verify(sign, &priv, (const uint8_t *)msg,
                              (int)strlen(msg), sig, sig_len) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "sign dsa test failed");
    } FINALLY {
        test_log_enable_errors();
        object_destroy(sign);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_sign_dsa);

/* OpenSSL 生成的固定 DSA 签名（SHA-256，raw r||s，各 28 字节） */
#define DSA_SIG_HEX \
    "deef6581328b4dc26604aca1e5c4a71875619fa6685f1209099765e7" \
    "cd8a715bff6b09425de4cca0083d9d58e3af97a0082fdd34775b71f7"

static int test_sign_dsa_openssl_vector(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    Sign *sign = NULL;
    sign_key_t pub;
    uint8_t p[256], q[64], g[256], y[256], sig[128];
    const char *msg = "libobject dsa test message";
    int sig_len = DSA_Q_LEN * 2;
    int ret = 0;

    TRY {
        test_log_disable_errors();
        THROW_IF(hex_decode(DSA_P_HEX, p, sizeof(p)) != 128, -1);
        THROW_IF(hex_decode(DSA_Q_HEX, q, sizeof(q)) != DSA_Q_LEN, -1);
        THROW_IF(hex_decode(DSA_G_HEX, g, sizeof(g)) != 128, -1);
        THROW_IF(hex_decode(DSA_Y_HEX, y, sizeof(y)) != 128, -1);
        THROW_IF(hex_decode(DSA_SIG_HEX, sig, sizeof(sig)) != sig_len, -1);

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, "dsa-sha256"));

        memset(&pub, 0, sizeof(pub));
        pub.type = SIGN_KEY_DSA_PUBLIC;
        pub.p = p;
        pub.p_len = 128;
        pub.q = q;
        pub.q_len = DSA_Q_LEN;
        pub.g = g;
        pub.g_len = 128;
        pub.y = y;
        pub.y_len = 128;

        EXEC(sign->verify(sign, &pub, (const uint8_t *)msg,
                          (int)strlen(msg), sig, sig_len));

        /* 篡改签名必须失败 */
        sig[0] ^= 0x01;
        THROW_IF(sign->verify(sign, &pub, (const uint8_t *)msg,
                              (int)strlen(msg), sig, sig_len) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "sign dsa openssl vector failed");
    } FINALLY {
        test_log_enable_errors();
        object_destroy(sign);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_sign_dsa_openssl_vector);

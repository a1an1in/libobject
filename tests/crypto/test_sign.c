/**
 * @file test_sign.c
 * @Synopsis  Sign 门面（对象接口）测试：算法分派 + RSA/Ed25519 走门面
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/crypto/Sign.h>
#include <libobject/crypto/rsa_pkcs1.h>
#include <libobject/crypto/ed25519.h>

#define RSA_N_HEX \
    "80c6aa0854594d1f4308041054365eef9acbc08852eb9744431079701776c3561" \
    "2b30aa03ee5f9d01d8b990f0b91e1641a636aba6f3fb72d39017592231eb8c65" \
    "40a55551bc72e23de4fec2e1329bb598aae740e5385a0967b2e58286cacc629f" \
    "a6ccaa184811c1636fe21cf1922c0a5ab31d1d4285dd7df839c14cefb803517"

#define RSA_D_HEX \
    "2922cd180211d0c006c29dc1b594f4b8a78324caa76a5894d6b381875c077518" \
    "9eba90cf65a84327c6f85bf96161c5551bd4dc3817e78b95279b9eba02fc025b" \
    "e753fc9a4f57fc3e76480914e03ed415a3006be8e15cbb1cfebbc6db3bfd2ce6" \
    "b6fe223f4c0dc9731afa21a79ac676f323970f86a00e26ea3de1150c4d6578c9"

#define RSA_SIG_HEX \
    "1746119dfb0a5b50e052410cbb194173d1914a7aa1859f4db613a01e07d037b5" \
    "60ab5b0697cc4c192d743ad5f686d9c7b7162942cf98341509a99f9f047bc4c5" \
    "e0bfb67e20514e58d569d6c458be8079ef06ea243ccd39a968870c6ab5232c0f" \
    "c27c8f1bbac9cb33bd25ffe4d8e9b88d5c4028c21251ac3b2b048ca1cbe82c1d"

static const char *g_msg = "libobject ssh rsa test message";

static int __hex2bin(const char *hex, uint8_t *out, int out_size)
{
    int i, len = (int)strlen(hex) / 2;

    if (len > out_size) return -1;
    for (i = 0; i < len; i++) {
        unsigned int v;
        if (sscanf(hex + i * 2, "%2x", &v) != 1) return -1;
        out[i] = (uint8_t)v;
    }

    return len;
}

static int test_sign_dispatch(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    Sign *sign = NULL;
    int ret;

    TRY {
        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);

        EXEC(sign->set_alg(sign, "rsa-sha256"));
        THROW_IF(sign->alg != SIGN_ALG_RSA_SHA256, -1);
        EXEC(sign->set_alg(sign, "rsa-sha512"));
        THROW_IF(sign->alg != SIGN_ALG_RSA_SHA512, -1);
        EXEC(sign->set_alg(sign, "ed25519"));
        THROW_IF(sign->alg != SIGN_ALG_ED25519, -1);
        THROW_IF(sign->alg != SIGN_ALG_ED25519, -1);

        /* 未知算法必须失败 */
        THROW_IF(sign->set_alg(sign, "unknown") > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "sign dispatch failed");
    } FINALLY {
        object_destroy(sign);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_sign_dispatch);

static int test_sign_rsa(TEST_ENTRY *entry, void *argc, void *argv)
{
    static const uint8_t e[3] = { 0x01, 0x00, 0x01 };
    allocator_t *allocator = allocator_get_default_instance();
    uint8_t n[128], d[128], expect[128], sig[128];
    sign_key_t priv_key, pub_key;
    Sign *sign = NULL;
    int sig_len, ret;

    TRY {
        THROW_IF(__hex2bin(RSA_N_HEX, n, sizeof(n)) != 128, -1);
        THROW_IF(__hex2bin(RSA_D_HEX, d, sizeof(d)) != 128, -1);
        THROW_IF(__hex2bin(RSA_SIG_HEX, expect, sizeof(expect)) != 128, -1);

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, "rsa-sha256"));

        memset(&priv_key, 0, sizeof(priv_key));
        priv_key.type = SIGN_KEY_RSA_PRIVATE;
        priv_key.n = n;
        priv_key.n_len = 128;
        priv_key.d = d;
        priv_key.d_len = 128;

        sig_len = sizeof(sig);
        EXEC(sign->sign(sign, &priv_key, (const uint8_t *)g_msg,
                        (int)strlen(g_msg), sig, &sig_len));
        THROW_IF(sig_len != 128, -1);
        THROW_IF(memcmp(sig, expect, 128) != 0, -1);

        memset(&pub_key, 0, sizeof(pub_key));
        pub_key.type = SIGN_KEY_RSA_PUBLIC;
        pub_key.n = n;
        pub_key.n_len = 128;
        pub_key.e = e;
        pub_key.e_len = 3;

        EXEC(sign->verify(sign, &pub_key, (const uint8_t *)g_msg,
                          (int)strlen(g_msg), sig, sig_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "sign rsa facade failed");
    } FINALLY {
        object_destroy(sign);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_sign_rsa);

static int test_sign_ed25519(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    uint8_t seed[32], pub[32], priv[64];
    uint8_t expect[64], sig[64];
    const uint8_t msg[1] = { 0x72 };
    sign_key_t priv_key, pub_key;
    Sign *sign = NULL;
    int sig_len, ret;

    TRY {
        THROW_IF(__hex2bin("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
                           seed, 32) != 32, -1);
        THROW_IF(__hex2bin("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c",
                           pub, 32) != 32, -1);
        THROW_IF(__hex2bin(
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
            "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
            expect, 64) != 64, -1);

        memcpy(priv, seed, 32);
        memcpy(priv + 32, pub, 32);

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, "ed25519"));

        memset(&priv_key, 0, sizeof(priv_key));
        priv_key.type = SIGN_KEY_ED25519_PRIVATE;
        priv_key.priv = priv;
        priv_key.priv_len = 64;

        sig_len = sizeof(sig);
        EXEC(sign->sign(sign, &priv_key, msg, 1, sig, &sig_len));
        THROW_IF(sig_len != 64, -1);
        THROW_IF(memcmp(sig, expect, 64) != 0, -1);

        memset(&pub_key, 0, sizeof(pub_key));
        pub_key.type = SIGN_KEY_ED25519_PUBLIC;
        pub_key.pub = pub;
        pub_key.pub_len = 32;

        EXEC(sign->verify(sign, &pub_key, msg, 1, sig, 64));

        /* 键类型不匹配必须失败 */
        THROW_IF(sign->verify(sign, &priv_key, msg, 1, sig, 64) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "sign ed25519 facade failed");
    } FINALLY {
        object_destroy(sign);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_sign_ed25519);

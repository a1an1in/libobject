/**
 * @file test_ssh_hostkey.c
 * @Synopsis  SSH 主机密钥/签名 blob 解析与 KEX 验签测试
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_hostkey.h>
#include <libobject/net/ssh/ssh_wire.h>
#include <libobject/crypto/Sign.h>
#include <libobject/encoding/hex.h>
#include "../test_log.h"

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

#define ED_SEED_HEX \
    "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60"
#define ED_PUB_HEX \
    "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"

/* 构造 host key blob / signature blob 的公共步骤 */
static int hostkey_build_ed25519(uint8_t *out, int cap, int *out_len,
                                   const uint8_t pub[32])
{
    int off = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_wire_put_cstring(out, cap, &off, "ssh-ed25519"));
        EXEC(ssh_wire_put_string(out, cap, &off, pub, 32));
        *out_len = off;
    } CATCH (ret) {
    }

    return ret;
}

static int hostkey_build_rsa(uint8_t *out, int cap, int *out_len,
                               const uint8_t *n, int n_len,
                               const uint8_t *e, int e_len)
{
    int off = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_wire_put_cstring(out, cap, &off, "ssh-rsa"));
        EXEC(ssh_wire_put_mpint(out, cap, &off, e, e_len));
        EXEC(ssh_wire_put_mpint(out, cap, &off, n, n_len));
        *out_len = off;
    } CATCH (ret) {
    }

    return ret;
}

static int hostkey_build_sig_blob(uint8_t *out, int cap, int *out_len,
                            const char *alg, const uint8_t *sig, int sig_len)
{
    int off = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_wire_put_cstring(out, cap, &off, alg));
        EXEC(ssh_wire_put_string(out, cap, &off, sig, sig_len));
        *out_len = off;
    } CATCH (ret) {
    }

    return ret;
}

static int test_ssh_hostkey_ed25519(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    uint8_t seed[32], pub[32], priv[64];
    uint8_t h[32];
    uint8_t k_s[128], sig_blob[128], raw_sig[64], bad_sig[64], bad_h[32];
    sign_key_t key, priv_key;
    Sign *sign = NULL;
    int k_s_len = 0, sig_blob_len = 0, sig_len = 0;
    int i, ret = 0;

    TRY {
        test_log_disable_errors();
        THROW_IF(hex_decode(ED_SEED_HEX, seed, sizeof(seed)) != 32, -1);
        THROW_IF(hex_decode(ED_PUB_HEX, pub, sizeof(pub)) != 32, -1);
        memcpy(priv, seed, 32);
        memcpy(priv + 32, pub, 32);
        for (i = 0; i < 32; i++) {
            h[i] = (uint8_t)(0x20 + i);
        }

        /* 用私钥对 H 签名，再按 SSH 签名 blob 封装 */
        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, "ed25519"));

        memset(&priv_key, 0, sizeof(priv_key));
        priv_key.type = SIGN_KEY_ED25519_PRIVATE;
        priv_key.priv = priv;
        priv_key.priv_len = 64;

        sig_len = sizeof(raw_sig);
        EXEC(sign->sign(sign, &priv_key, h, sizeof(h), raw_sig, &sig_len));
        THROW_IF(sig_len != 64, -1);

        EXEC(hostkey_build_ed25519(k_s, sizeof(k_s), &k_s_len, pub));
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              "ssh-ed25519", raw_sig, 64));

        /* 主机密钥解析 */
        memset(&key, 0, sizeof(key));
        THROW_IF(ssh_hostkey_decode(k_s, k_s_len, &key,
                                    (char[32]){0}, 32) != 1, -1);
        THROW_IF(key.type != SIGN_KEY_ED25519_PUBLIC, -1);
        THROW_IF(key.pub_len != 32, -1);
        THROW_IF(memcmp(key.pub, pub, 32) != 0, -1);

        /* 验签成功 */
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len,
                                    h, sizeof(h)) != 1, -1);

        /* 篡改 H 必须失败 */
        memcpy(bad_h, h, sizeof(h));
        bad_h[5] ^= 0x01;
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len,
                                    bad_h, sizeof(bad_h)) > 0, -1);

        /* 篡改签名必须失败 */
        memcpy(bad_sig, raw_sig, sizeof(raw_sig));
        bad_sig[10] ^= 0x01;
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              "ssh-ed25519", bad_sig, 64));
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len,
                                    h, sizeof(h)) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh hostkey ed25519 failed");
    } FINALLY {
        test_log_enable_errors();
        object_destroy(sign);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_hostkey_ed25519);

static int hostkey_rsa_sign_and_verify(const char *sign_alg, const char *sig_name)
{
    allocator_t *allocator = allocator_get_default_instance();
    uint8_t n[128], d[128], h[32];
    static const uint8_t e[3] = { 0x01, 0x00, 0x01 };
    uint8_t k_s[256], sig_blob[256], raw_sig[128], bad_sig[128];
    sign_key_t key, priv_key;
    Sign *sign = NULL;
    int k_s_len = 0, sig_blob_len = 0, sig_len = 0;
    int i, ret = 0;

    TRY {
        THROW_IF(hex_decode(RSA_N_HEX, n, sizeof(n)) != 128, -1);
        THROW_IF(hex_decode(RSA_D_HEX, d, sizeof(d)) != 128, -1);
        for (i = 0; i < 32; i++) {
            h[i] = (uint8_t)(0x80 + i);
        }

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, (char *)sign_alg));

        memset(&priv_key, 0, sizeof(priv_key));
        priv_key.type = SIGN_KEY_RSA_PRIVATE;
        priv_key.n = n;
        priv_key.n_len = 128;
        priv_key.d = d;
        priv_key.d_len = 128;

        sig_len = sizeof(raw_sig);
        EXEC(sign->sign(sign, &priv_key, h, sizeof(h), raw_sig, &sig_len));
        THROW_IF(sig_len != 128, -1);

        EXEC(hostkey_build_rsa(k_s, sizeof(k_s), &k_s_len,
                                 n, sizeof(n), e, sizeof(e)));
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              sig_name, raw_sig, sig_len));

        /* 主机密钥解析 */
        memset(&key, 0, sizeof(key));
        THROW_IF(ssh_hostkey_decode(k_s, k_s_len, &key,
                                    (char[32]){0}, 32) != 1, -1);
        THROW_IF(key.type != SIGN_KEY_RSA_PUBLIC, -1);
        THROW_IF(key.n_len != 128, -1);
        THROW_IF(memcmp(key.n, n, 128) != 0, -1);
        THROW_IF(key.e_len != 3, -1);
        THROW_IF(memcmp(key.e, e, 3) != 0, -1);

        /* 验签成功 */
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len,
                                    h, sizeof(h)) != 1, -1);

        /* 篡改签名必须失败 */
        memcpy(bad_sig, raw_sig, sizeof(raw_sig));
        bad_sig[64] ^= 0x01;
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              sig_name, bad_sig, sig_len));
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len,
                                    h, sizeof(h)) > 0, -1);
        ret = 1;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh hostkey rsa (%s) failed", sig_name);
    } FINALLY {
        object_destroy(sign);
    }

    return ret;
}

static int test_ssh_hostkey_rsa(TEST_ENTRY *entry, void *argc, void *argv)
{
    int ret = 0;

    TRY {
        test_log_disable_errors();
        EXEC(hostkey_rsa_sign_and_verify("rsa-sha256", "rsa-sha2-256"));
        EXEC(hostkey_rsa_sign_and_verify("rsa-sha512", "rsa-sha2-512"));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh hostkey rsa failed");
    } FINALLY {
        test_log_enable_errors();
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_hostkey_rsa);

static int test_ssh_hostkey_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t pub[32], h[32];
    uint8_t k_s[128], sig_blob[128], raw_sig[64];
    int k_s_len = 0, sig_blob_len = 0;
    int i, ret = 0;

    TRY {
        test_log_disable_errors();
        THROW_IF(hex_decode(ED_PUB_HEX, pub, sizeof(pub)) != 32, -1);
        for (i = 0; i < 32; i++) {
            h[i] = (uint8_t)i;
        }
        memset(raw_sig, 0xa5, sizeof(raw_sig));

        EXEC(hostkey_build_ed25519(k_s, sizeof(k_s), &k_s_len, pub));
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              "ssh-ed25519", raw_sig, sizeof(raw_sig)));

        /* ssh-rsa（SHA-1）签名算法必须被拒绝 */
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              "ssh-rsa", raw_sig, sizeof(raw_sig)));
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len,
                                    h, sizeof(h)) > 0, -1);

        /* 未知签名算法 */
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              "ecdsa-sha2-nistp256", raw_sig, sizeof(raw_sig)));
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len,
                                    h, sizeof(h)) > 0, -1);

        /* 主机密钥 blob 截断（少一个字节） */
        EXEC(hostkey_build_sig_blob(sig_blob, sizeof(sig_blob), &sig_blob_len,
                              "ssh-ed25519", raw_sig, sizeof(raw_sig)));
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len - 1, sig_blob, sig_blob_len,
                                    h, sizeof(h)) > 0, -1);

        /* 签名 blob 截断 */
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len, sig_blob, sig_blob_len - 1,
                                    h, sizeof(h)) > 0, -1);

        /* 主机密钥 blob 尾部多余字节 */
        k_s[k_s_len] = 0x00;
        THROW_IF(ssh_hostkey_verify(k_s, k_s_len + 1, sig_blob, sig_blob_len,
                                    h, sizeof(h)) > 0, -1);

        /* 主机密钥类型与签名算法不匹配 */
        {
            int off = 0;
            uint8_t rsa_k_s[64], rsa_sig_blob[128];

            EXEC(ssh_wire_put_cstring(rsa_k_s, sizeof(rsa_k_s), &off,
                                      "ssh-ed25519"));
            EXEC(ssh_wire_put_string(rsa_k_s, sizeof(rsa_k_s), &off,
                                     pub, sizeof(pub)));
            k_s_len = off;

            off = 0;
            EXEC(ssh_wire_put_cstring(rsa_sig_blob, sizeof(rsa_sig_blob), &off,
                                      "rsa-sha2-256"));
            EXEC(ssh_wire_put_string(rsa_sig_blob, sizeof(rsa_sig_blob), &off,
                                     raw_sig, sizeof(raw_sig)));
            sig_blob_len = off;

            THROW_IF(ssh_hostkey_verify(k_s, k_s_len,
                                        rsa_sig_blob, sig_blob_len,
                                        h, sizeof(h)) > 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh hostkey negative case failed");
    } FINALLY {
        test_log_enable_errors();
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_hostkey_negative);

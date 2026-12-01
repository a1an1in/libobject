/**
 * @file test_rsa_pkcs1.c
 * @Synopsis  RSA PKCS#1 v1.5 验签/签名 KAT（向量由 Python 生成并交叉验证）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/crypto/rsa_pkcs1.h>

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

#define SIG256_HEX \
    "1746119dfb0a5b50e052410cbb194173d1914a7aa1859f4db613a01e07d037b5" \
    "60ab5b0697cc4c192d743ad5f686d9c7b7162942cf98341509a99f9f047bc4c5" \
    "e0bfb67e20514e58d569d6c458be8079ef06ea243ccd39a968870c6ab5232c0f" \
    "c27c8f1bbac9cb33bd25ffe4d8e9b88d5c4028c21251ac3b2b048ca1cbe82c1d"

#define SIG512_HEX \
    "0aeec8b6846e8edda2d8b5428c82c7a59b7a7e580eb01c0f3ad45e7516d4900" \
    "e5bcf8948bd82b355077e6445a3d3fbee22cad09be385e2301f9aa2110e6f140" \
    "620b32174de341e598ba9bef0b89e6890de7deef324f6ec5a55cd93977cea681" \
    "bd31ef6212372def26188ce83b4418b7a1731da0f513f899222b459ae2b68a3ac"

static const char *g_msg = "libobject ssh rsa test message";
static const uint8_t g_e[3] = { 0x01, 0x00, 0x01 };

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

static int test_rsa_pkcs1_verify(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t n[128], sig256[128], sig512[128];
    int ret = 0;

    TRY {
        THROW_IF(__hex2bin(RSA_N_HEX, n, sizeof(n)) != 128, -1);
        THROW_IF(__hex2bin(SIG256_HEX, sig256, sizeof(sig256)) != 128, -1);
        THROW_IF(__hex2bin(SIG512_HEX, sig512, sizeof(sig512)) != 128, -1);

        EXEC(rsa_pkcs1_verify(RSA_HASH_SHA256, n, 128, g_e, 3,
                              (const uint8_t *)g_msg, (int)strlen(g_msg),
                              sig256, 128));
        EXEC(rsa_pkcs1_verify(RSA_HASH_SHA512, n, 128, g_e, 3,
                              (const uint8_t *)g_msg, (int)strlen(g_msg),
                              sig512, 128));
        ret = 1;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "rsa verify failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_rsa_pkcs1_verify);

static int test_rsa_pkcs1_sign(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t n[128], d[128];
    uint8_t expect256[128], expect512[128];
    uint8_t sig[128];
    int sig_len, ret = 0;

    TRY {
        THROW_IF(__hex2bin(RSA_N_HEX, n, sizeof(n)) != 128, -1);
        THROW_IF(__hex2bin(RSA_D_HEX, d, sizeof(d)) != 128, -1);
        THROW_IF(__hex2bin(SIG256_HEX, expect256, sizeof(expect256)) != 128, -1);
        THROW_IF(__hex2bin(SIG512_HEX, expect512, sizeof(expect512)) != 128, -1);

        /* PKCS#1 v1.5 是确定性签名：同输入必须得到相同字节 */
        sig_len = sizeof(sig);
        EXEC(rsa_pkcs1_sign(RSA_HASH_SHA256, n, 128, d, 128,
                            (const uint8_t *)g_msg, (int)strlen(g_msg),
                            sig, &sig_len));
        THROW_IF(sig_len != 128, -1);
        THROW_IF(memcmp(sig, expect256, 128) != 0, -1);

        sig_len = sizeof(sig);
        EXEC(rsa_pkcs1_sign(RSA_HASH_SHA512, n, 128, d, 128,
                            (const uint8_t *)g_msg, (int)strlen(g_msg),
                            sig, &sig_len));
        THROW_IF(sig_len != 128, -1);
        THROW_IF(memcmp(sig, expect512, 128) != 0, -1);
        ret = 1;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "rsa sign failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_rsa_pkcs1_sign);

static int test_rsa_pkcs1_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t n[128], sig[128], bad[128];
    int ret;

    TRY {
        THROW_IF(__hex2bin(RSA_N_HEX, n, sizeof(n)) != 128, -1);
        THROW_IF(__hex2bin(SIG256_HEX, sig, sizeof(sig)) != 128, -1);

        /* 篡改签名 */
        memcpy(bad, sig, 128);
        bad[64] ^= 0x01;
        THROW_IF(rsa_pkcs1_verify(RSA_HASH_SHA256, n, 128, g_e, 3,
                                  (const uint8_t *)g_msg, (int)strlen(g_msg),
                                  bad, 128) > 0, -1);

        /* 错误消息 */
        THROW_IF(rsa_pkcs1_verify(RSA_HASH_SHA256, n, 128, g_e, 3,
                                  (const uint8_t *)"wrong message", 13,
                                  sig, 128) > 0, -1);

        /* 哈希算法不匹配（SHA-256 签名用 SHA-512 校验） */
        THROW_IF(rsa_pkcs1_verify(RSA_HASH_SHA512, n, 128, g_e, 3,
                                  (const uint8_t *)g_msg, (int)strlen(g_msg),
                                  sig, 128) > 0, -1);

        /* 签名长度不合法 */
        THROW_IF(rsa_pkcs1_verify(RSA_HASH_SHA256, n, 128, g_e, 3,
                                  (const uint8_t *)g_msg, (int)strlen(g_msg),
                                  sig, 64) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "rsa negative case failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_rsa_pkcs1_negative);

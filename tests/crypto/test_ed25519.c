/**
 * @file test_ed25519.c
 * @Synopsis  Ed25519 KAT（RFC 8032 §7.1 向量 1~3）+ 负向用例
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/crypto/ed25519.h>

typedef struct {
    const char *seed;
    const char *pub;
    const char *msg;
    const char *sig;
} ed_case_t;

/* RFC 8032 §7.1 */
static const ed_case_t g_cases[] = {
    {
        "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
        "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
        "",
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"
    },
    {
        "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
        "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c",
        "72",
        "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
        "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"
    },
    {
        "c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
        "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025",
        "af82",
        "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
        "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"
    },
};

#define ED_CASE_NUM (sizeof(g_cases) / sizeof(g_cases[0]))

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

static int test_ed25519_pubkey(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t seed[32], expect[32], pub[32];
    unsigned int i;
    int ret = 0;

    TRY {
        for (i = 0; i < ED_CASE_NUM; i++) {
            THROW_IF(__hex2bin(g_cases[i].seed, seed, 32) != 32, -1);
            THROW_IF(__hex2bin(g_cases[i].pub, expect, 32) != 32, -1);
            EXEC(ed25519_pubkey_from_seed(pub, seed));
            THROW_IF(memcmp(pub, expect, 32) != 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 pubkey mismatch (case %u)", i);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ed25519_pubkey);

static int test_ed25519_sign(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t seed[32], pub[32], priv[64];
    uint8_t msg[8];
    uint8_t expect_sig[64], sig[64];
    int msg_len;
    unsigned int i;
    int ret = 0;

    TRY {
        for (i = 0; i < ED_CASE_NUM; i++) {
            THROW_IF(__hex2bin(g_cases[i].seed, seed, 32) != 32, -1);
            THROW_IF(__hex2bin(g_cases[i].pub, pub, 32) != 32, -1);
            THROW_IF(__hex2bin(g_cases[i].sig, expect_sig, 64) != 64, -1);
            msg_len = __hex2bin(g_cases[i].msg, msg, sizeof(msg));
            THROW_IF(msg_len < 0, -1);

            memcpy(priv, seed, 32);
            memcpy(priv + 32, pub, 32);

            EXEC(ed25519_sign(priv, msg, msg_len, sig));
            THROW_IF(memcmp(sig, expect_sig, 64) != 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 sign mismatch (case %u)", i);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ed25519_sign);

static int test_ed25519_verify(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t pub[32], sig[64], msg[8];
    int msg_len;
    unsigned int i;
    int ret = 0;

    TRY {
        for (i = 0; i < ED_CASE_NUM; i++) {
            THROW_IF(__hex2bin(g_cases[i].pub, pub, 32) != 32, -1);
            THROW_IF(__hex2bin(g_cases[i].sig, sig, 64) != 64, -1);
            msg_len = __hex2bin(g_cases[i].msg, msg, sizeof(msg));
            THROW_IF(msg_len < 0, -1);

            EXEC(ed25519_verify(pub, msg, msg_len, sig));
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 verify failed (case %u)", i);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ed25519_verify);

static int test_ed25519_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t pub[32], sig[64], bad[64], msg[8], seed[32], priv[64];
    int msg_len;
    int ret;

    TRY {
        THROW_IF(__hex2bin(g_cases[1].seed, seed, 32) != 32, -1);
        THROW_IF(__hex2bin(g_cases[1].pub, pub, 32) != 32, -1);
        THROW_IF(__hex2bin(g_cases[1].sig, sig, 64) != 64, -1);
        msg_len = __hex2bin(g_cases[1].msg, msg, sizeof(msg));

        /* 篡改签名 */
        memcpy(bad, sig, 64);
        bad[3] ^= 0x01;
        THROW_IF(ed25519_verify(pub, msg, msg_len, bad) > 0, -1);

        /* 错误消息 */
        THROW_IF(ed25519_verify(pub, (const uint8_t *)"wrong", 5, sig) > 0, -1);

        /* S >= L：把 S 直接设为 L 的小端编码，必须拒绝 */
        memcpy(bad, sig, 64);
        {
            static const uint8_t L_le[32] = {
                0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58,
                0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10
            };
            memcpy(bad + 32, L_le, 32);
        }
        THROW_IF(ed25519_verify(pub, msg, msg_len, bad) > 0, -1);

        /* 非法公钥（非曲线点）：全 0xff 的 y */
        memset(bad, 0xff, 32);
        THROW_IF(ed25519_verify(bad, msg, msg_len, sig) > 0, -1);

        (void)priv;
        ret = 1;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ed25519 negative case failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ed25519_negative);

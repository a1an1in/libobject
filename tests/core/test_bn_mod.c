/**
 * @file test_bn_mod.c
 * @Synopsis  bn_mod（a mod m）KAT：小整数 / 128-bit / 偶数模 / 2048-bit / 边界
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/core/utils/bn/big_number.h>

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

static int __check_mod(const char *a_hex, const char *mod_hex, const char *expect_hex)
{
    uint8_t a[512], m[512], expect[512], out[512];
    int a_len, mod_len, expect_len, out_len = 0;
    int ret = 0;

    TRY {
        a_len = __hex2bin(a_hex, a, sizeof(a));
        mod_len = __hex2bin(mod_hex, m, sizeof(m));
        expect_len = __hex2bin(expect_hex, expect, sizeof(expect));
        THROW_IF(a_len <= 0 || mod_len <= 0, -1);
        THROW_IF(expect_len != mod_len, -1);

        EXEC(bn_mod(out, sizeof(out), &out_len, a, a_len, m, mod_len));
        THROW_IF(out_len != mod_len, -1);
        THROW_IF(memcmp(out, expect, mod_len) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_mod mismatch: a=%s mod=%s", a_hex, mod_hex);
    }

    return ret;
}

static int test_bn_mod(TEST_ENTRY *entry, void *argc, void *argv)
{
    int ret = 0;

    TRY {
        /* 100 mod 7 = 2 */
        EXEC(ret = __check_mod("64", "07", "02"));
        /* a < m：5 mod 7 = 5 */
        EXEC(ret = __check_mod("05", "07", "05"));
        /* a == m：1009 mod 1009 = 0 */
        EXEC(ret = __check_mod("03f1", "03f1", "0000"));
        /* a == 0 */
        EXEC(ret = __check_mod("00", "07", "00"));
        /* 128-bit a mod 128-bit m */
        EXEC(ret = __check_mod("123456789abcdef0fedcba9876543210",
                               "10000000000000000000000000000061",
                               "023456789abcdef0fedcba98765431af"));
        /* 偶数模（不走 Montgomery）：123456789 mod 1000 = 789 */
        EXEC(ret = __check_mod("075bcd15", "03e8", "0315"));
    } CATCH (ret) {
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_mod);

static int test_bn_mod_big(TEST_ENTRY *entry, void *argc, void *argv)
{
    int ret = 0;

    TRY {
        /* 2048-bit a mod 1024-bit m（与 Python pow 对照生成） */
        EXEC(ret = __check_mod(
            "abf702e6e00902c77ebff206867347214cdd2055930d6eaf14f4733f3e7d1bfb"
            "c7a2ea20b2f14c942e05319acb5c74273f98e2774cbd87ad5c90a9587403e430"
            "ec66a78795e761d17731af10506bf2efc6f877186d76b07e881ed162ae2eb154"
            "7f15052434b9b5df9e7769b10f4205b4907a70c31012f037b64ce4228c38fb29"
            "18f135d25f557203301850c5a38fd547923a736994e3bf911a61dbe22e44158b"
            "ae97ba94d0eda82f8f6d05584ef8aa38922766581e27a1c08a6a63ec24ede6a4"
            "6b4cb2424a23d5962217beaddbc496cb8e81973e0becd7b03898d190f9ebdacc"
            "0cb1e29c658cda1495e60af593bd04cf0fd630f1f29d0da9953f48f1a09f76b5",
            "d0b8599c39263059f28c105d1fb17c2390c192cfd3ac94af0f21ddb66cad4a26"
            "8d116ece1738f7d93d9c172411e20b8f6b0d549b6f03675a1600a35a099950d8"
            "36f675cc81e74ef5e8e25d940ed904759531985d5d9dc9f81818e811892f902b"
            "d23f0824128b2f330c5c7fd0a6a3a4506513270e269e0d37f2a74de452e6b439",
            "23355939c4a809e88a8f48313b738a2980958b074dec77c6a81525ef72cc1efb"
            "57903a75d9e203a7f47337b170278de16adbca648311bc8f616982565439f7ae"
            "48698c9d5ec9b52437038662dd61a434ea38137bf42757335f1aa8be23a6c6e5"
            "ef4f6c3bcd93cc88ef042f269cc4e5fd1217169a568e1bc2ffb61f3e4fb5d357"));
    } CATCH (ret) {
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_mod_big);

static int test_bn_mod_invalid(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t a[4] = { 0x01, 0x02, 0x03, 0x04 };
    uint8_t zero[4] = { 0, 0, 0, 0 };
    uint8_t m[4] = { 0x00, 0x00, 0x03, 0xe8 };
    uint8_t out[8];
    int out_len = 0;
    int ret;

    TRY {
        /* 模数为 0 */
        THROW_IF(bn_mod(out, sizeof(out), &out_len, a, 4, zero, 4) > 0, -1);
        /* 输出缓冲不足（模数 4 字节，dest 只有 2 字节） */
        THROW_IF(bn_mod(out, 2, &out_len, a, 4, m, 4) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_mod invalid-input check failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_mod_invalid);

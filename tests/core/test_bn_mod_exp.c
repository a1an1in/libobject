/**
 * @file test_bn_mod_exp.c
 * @Synopsis  大数模幂 KAT（Montgomery），供 RSA / DH-group14 使用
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

static int __check_mod_exp(const char *base_hex, const char *exp_hex,
                           const char *mod_hex, const char *expect_hex)
{
    uint8_t base[512], exp[512], mod[512], expect[512], out[512];
    int base_len, exp_len, mod_len, expect_len, out_len = 0;
    int ret = 0;

    TRY {
        base_len = __hex2bin(base_hex, base, sizeof(base));
        exp_len = __hex2bin(exp_hex, exp, sizeof(exp));
        mod_len = __hex2bin(mod_hex, mod, sizeof(mod));
        expect_len = __hex2bin(expect_hex, expect, sizeof(expect));
        THROW_IF(base_len <= 0 || exp_len < 0 || mod_len <= 0, -1);
        THROW_IF(expect_len != mod_len, -1);

        EXEC(bn_mod_exp(out, sizeof(out), &out_len, base, base_len,
                        exp, exp_len, mod, mod_len));
        THROW_IF(out_len != mod_len, -1);
        THROW_IF(memcmp(out, expect, mod_len) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_mod_exp mismatch");
    }

    return ret;
}

static int test_bn_mod_exp(TEST_ENTRY *entry, void *argc, void *argv)
{
    int ret = 0;

    TRY {
        /* 小整数：2^10 mod 1009 = 15 */
        EXEC(ret = __check_mod_exp("02", "0a", "03f1", "000f"));

        /* 64-bit base / 128-bit mod */
        EXEC(ret = __check_mod_exp("1234567890abcdef", "010001",
            "fedcba9876543210fedcba9876543211",
            "5e076336799f1768a0474949bec919fd"));

        /* 128-bit 全 1 模（2^128-5） */
        EXEC(ret = __check_mod_exp("0102030405060708090a0b0c0d0e0f10", "a5",
            "fffffffffffffffffffffffffffffffb",
            "527a7f795121cc1f1c36e90b7aeb3e57"));

        /* 2048-bit RSA 形状：base=0x1234567890abcdef, exp=65537 */
        EXEC(ret = __check_mod_exp("1234567890abcdef", "010001",
            "ec903f6be38b01e72e89e9f2dd288687f49456e14fc06b384408f08bbb156634"
            "b8cb8842070c58d870aaeecb8cef81305d5428b382dab1381b1ba5b4960e55ce"
            "9476c36e9cfce8d077925b84ebd6578865304a98408287b0b802c47fd7a878c1"
            "d755df988d8960a39903f4cb5455eb3aa5ea88f7f53019588e822f9a9b04393f"
            "89fb1806dc3fe2872a162b8dc835698d4dfc3c3b18c1c02ba946a04e9ff35ab3"
            "2cc9d354d76fd97074406663d3e1ec7409c9c31ae2f93909f4a3cc3052800e04"
            "23eb71643ac5c72715d25341edc5fe85e427f474114d9fceff3f3f8cfe53b312"
            "2a438f2a3172f4423bce14ab261db1d43fcb4b70f79a7ffce71b959224ceffef",
            "30dc82f6f3efe53bb1658ab2a30ac2003beb92d57a838bf825eefaba4bdf4591"
            "bc8b86a94340583c4737f239e5eddab6dcf1f82cb43515b26247e640c8fd2fb0"
            "96f3d067db2d161b60ffb9dc6f978ed5d03157b4b18da4d11a0ba18279b47652"
            "b24403da61df2c6323c65b6f766cf0cde2f67b4be8a4cfe2aab1dfab8b1e7036"
            "095903285f5b2d18b1ca42a8702d8a130c0dbd9337809f06a17592a62f606558"
            "59fde79f7ed4ca7fc722bb9761bee7bcceaab7e2f4103b8ba1d1535a910eee63"
            "e04fed53e76dc8fe329303151ae47b160f007185ef40ada68a7e56276c9a5559"
            "54b682b25dcfea402f5a7426a4ac340898748f62a0238d9839805bd099a40d8e"));

        /* 指数为 0：结果为 1 */
        EXEC(ret = __check_mod_exp("07", "", "03f1", "0001"));
    } CATCH (ret) {
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_mod_exp);

/* 非法输入：偶数模（Montgomery 不支持）必须失败；base >= mod 也必须失败 */
static int test_bn_mod_exp_invalid(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t out[64];
    uint8_t base[2] = {0x0f, 0xff};
    uint8_t exp[1] = {0x03};
    uint8_t even_mod[2] = {0x03, 0xf0};      /* 1008，偶数 */
    uint8_t small_mod[2] = {0x00, 0x0f};     /* 15 */
    int out_len = 0;
    int ret = 0;
    int rc;

    TRY {
        /* 偶数模 */
        rc = bn_mod_exp(out, sizeof(out), &out_len, base, 1, exp, 1, even_mod, 2);
        THROW_IF(rc > 0, -1);

        /* base >= mod */
        rc = bn_mod_exp(out, sizeof(out), &out_len, base, 2, exp, 1, small_mod, 2);
        THROW_IF(rc > 0, -1);

        /* 输出缓冲不足 */
        rc = bn_mod_exp(out, 1, &out_len, (uint8_t *)"\x02", 1, exp, 1,
                        (uint8_t *)"\x03\xf1", 2);
        THROW_IF(rc > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_mod_exp invalid-input check failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_mod_exp_invalid);

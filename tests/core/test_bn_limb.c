/**
 * @file test_bn_limb.c
 * @Synopsis  limb 核心层测试（加减/比较/乘法/字节序转换/Montgomery）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/core/utils/bn/bn_limb.h>

static int __limbs_equal(const bn_limb_t *a, const bn_limb_t *b, int n)
{
    return memcmp(a, b, (size_t)n * sizeof(bn_limb_t)) == 0;
}

static int test_bn_limb_add_sub(TEST_ENTRY *entry, void *argc, void *argv)
{
    /* x = 0xFFFFFFFF00000001, y = 0x00000001FFFFFFFF */
    bn_limb_t x[2] = { 0x00000001u, 0xFFFFFFFFu };
    bn_limb_t y[2] = { 0xFFFFFFFFu, 0x00000001u };
    bn_limb_t r[2] = { 0 };
    bn_limb_t expect_sum[2] = { 0x00000000u, 0x00000001u };
    bn_limb_t expect_diff[2] = { 0x00000002u, 0xFFFFFFFDu };
    int ret;

    TRY {
        /* 加法：两个 limb 都产生进位，最终 carry=1 */
        THROW_IF(bn_limb_add(r, x, y, 2) != 1, -1);
        THROW_IF(!__limbs_equal(r, expect_sum, 2), -1);

        /* 减法：x - y，无借位 */
        THROW_IF(bn_limb_sub(r, x, y, 2) != 0, -1);
        THROW_IF(!__limbs_equal(r, expect_diff, 2), -1);

        /* 比较 */
        THROW_IF(bn_limb_cmp(x, y, 2) != 1, -1);
        THROW_IF(bn_limb_cmp(y, x, 2) != -1, -1);
        THROW_IF(bn_limb_cmp(x, x, 2) != 0, -1);

        THROW_IF(bn_limb_is_zero(r, 2) == 1, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_limb add/sub/cmp failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_limb_add_sub);

static int test_bn_limb_mul(TEST_ENTRY *entry, void *argc, void *argv)
{
    /* a = 0x0123456789ABCDEF, b = 0xFEDCBA9876543210 */
    bn_limb_t a[2] = { 0x89ABCDEFu, 0x01234567u };
    bn_limb_t b[2] = { 0x76543210u, 0xFEDCBA98u };
    /* a*b = 0x0121FA00AD77D7422236D88FE5618CF0 */
    bn_limb_t expect[4] = {
        0xE5618CF0u, 0x2236D88Fu, 0xAD77D742u, 0x0121FA00u
    };
    bn_limb_t r[4] = { 0 };
    int ret;

    TRY {
        bn_limb_mul(r, a, b, 2);
        THROW_IF(!__limbs_equal(r, expect, 4), -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_limb_mul failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_limb_mul);

static int test_bn_limb_endian(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t be_in[8]  = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF };
    uint8_t be_out[8] = { 0 };
    bn_limb_t expect[2] = { 0x89ABCDEFu, 0x01234567u };
    bn_limb_t limbs[3] = { 0 };
    int ret;

    TRY {
        /* 大端字节串 -> limb（低字在前） */
        bn_limb_from_be(limbs, 3, be_in, 8);
        THROW_IF(!__limbs_equal(limbs, expect, 2), -1);
        THROW_IF(limbs[2] != 0, -1);              /* 高位补 0 */

        /* limb -> 大端字节串（往返一致） */
        bn_limb_to_be(be_out, 8, limbs, 3);
        THROW_IF(memcmp(be_in, be_out, 8) != 0, -1);

        /* 定长输出：3 limb（12 字节）左补 0 */
        {
            uint8_t padded[12] = { 0 };
            uint8_t expect_padded[12] = { 0, 0, 0, 0, 0x01, 0x23, 0x45, 0x67,
                                          0x89, 0xAB, 0xCD, 0xEF };

            bn_limb_to_be(padded, 12, limbs, 3);
            THROW_IF(memcmp(padded, expect_padded, 12) != 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_limb endian conversion failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_limb_endian);

static int test_bn_limb_mont(TEST_ENTRY *entry, void *argc, void *argv)
{
    /* m = 1009（奇数），n = 1 limb，R = 2^32 */
    bn_limb_t m[1] = { 1009 };
    bn_limb_t r2[2] = { 0 };
    bn_limb_t a[1] = { 123 };
    bn_limb_t b[1] = { 456 };
    bn_limb_t r[1] = { 0 };
    uint32_t n0inv;
    int ret;

    TRY {
        /* n0inv = -m^-1 mod 2^32 = 0x60eb72ef */
        n0inv = bn_limb_mont_n0inv(m[0]);
        THROW_IF(n0inv != 0x60eb72efu, -1);

        /* R^2 mod m = 2^64 mod 1009 = 0x180 */
        EXEC(bn_limb_mont_r2(r2, 1, m));
        THROW_IF(r2[0] != 0x180u, -1);

        /* Montgomery: 123*456*R^-1 mod 1009 = 0x1fe */
        bn_limb_mont_mul(r, a, b, m, n0inv, 1);
        THROW_IF(r[0] != 0x1feu, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_limb montgomery failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_limb_mont);

static int __hex2be(const char *hex, uint8_t *out, int out_size)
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

/* 128-bit Montgomery 已知答案（与 Python pow 对照生成） */
static int __mont128_case(const char *m_hex, const char *a_hex, const char *b_hex,
                          const char *expect_hex, uint32_t n0inv)
{
    uint8_t m_be[16], a_be[16], b_be[16], e_be[16];
    bn_limb_t m[4], a[4], b[4], r[4], expect[4];
    int ret = 0;

    TRY {
        THROW_IF(__hex2be(m_hex, m_be, 16) != 16, -1);
        THROW_IF(__hex2be(a_hex, a_be, 16) != 16, -1);
        THROW_IF(__hex2be(b_hex, b_be, 16) != 16, -1);
        THROW_IF(__hex2be(expect_hex, e_be, 16) != 16, -1);

        bn_limb_from_be(m, 4, m_be, 16);
        bn_limb_from_be(a, 4, a_be, 16);
        bn_limb_from_be(b, 4, b_be, 16);
        bn_limb_from_be(expect, 4, e_be, 16);

        THROW_IF(bn_limb_mont_n0inv(m[0]) != n0inv, -1);
        bn_limb_mont_mul(r, a, b, m, n0inv, 4);
        THROW_IF(!__limbs_equal(r, expect, 4), -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "mont128 mismatch: %s", m_hex);
    }

    return ret;
}

static int test_bn_limb_mont_128(TEST_ENTRY *entry, void *argc, void *argv)
{
    int ret = 0;

    TRY {
        EXEC(ret = __mont128_case(
            "ffffffffffffffffffffffffffffff61",
            "0123456789abcdef0011223344556677",
            "8899aabbccddeeff1122334455667788",
            "0640708b8310933fdf63a7aeccd66e4b",
            0x2eb11b5fu));

        EXEC(ret = __mont128_case(
            "fedcba9876543210fedcba9876543211",
            "deadbeefcafebabe0123456789abcdef",
            "00112233445566778899aabbccddeeff",
            "7fe0b7aae96763fe4132bb076c8873e9",
            0x0fef010fu));
    } CATCH (ret) {
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_limb_mont_128);

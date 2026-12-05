/**
 * @file test_bn_prime.c
 * @Synopsis  bn_prime / bn_rand 测试（含 64-bit 确定性素性验证）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/core/utils/bn/big_number.h>
#include "../test_log.h"

/* ---------------- 64-bit 确定性 Miller-Rabin（测试侧独立实现） ---------------- */

typedef unsigned long long u64;
typedef unsigned __int128  u128;

static u64 __mul_mod(u64 a, u64 b, u64 m)
{
    return (u64)((u128)a * b % m);
}

static u64 __pow_mod(u64 a, u64 e, u64 m)
{
    u64 r = 1 % m;

    a %= m;
    while (e) {
        if (e & 1) {
            r = __mul_mod(r, a, m);
        }
        a = __mul_mod(a, a, m);
        e >>= 1;
    }

    return r;
}

static int __is_prime_u64(u64 n)
{
    static const u64 bases[] = {
        2, 325, 9375, 28178, 450775, 9780504, 1795265022
    };
    u64 d, x;
    int s = 0, i, r;

    if (n < 2) return 0;
    if (n == 2 || n == 3) return 1;
    if ((n & 1) == 0) return 0;

    d = n - 1;
    while ((d & 1) == 0) {
        d >>= 1;
        s++;
    }

    for (r = 0; r < (int)(sizeof(bases) / sizeof(bases[0])); r++) {
        u64 a = bases[r] % n;

        if (a == 0) continue;
        x = __pow_mod(a, d, n);
        if (x == 1 || x == n - 1) continue;
        for (i = 1; i < s; i++) {
            x = __mul_mod(x, x, n);
            if (x == n - 1) break;
        }
        if (i == s) return 0;
    }

    return 1;
}

static u64 __be_to_u64(const uint8_t *be, int bytes)
{
    u64 v = 0;
    int i;

    for (i = 0; i < bytes; i++) {
        v = (v << 8) | be[i];
    }

    return v;
}

/* ---------------- 测试用例 ---------------- */

static int test_bn_prime_64(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t p[8];
    int p_len = 0;
    u64 v;
    int ret;

    TRY {
        EXEC(bn_prime(p, sizeof(p), &p_len, 64));
        THROW_IF(p_len != 8, -1);
        THROW_IF((p[0] & 0x80) == 0, -1);          /* 恰好 64 位 */
        THROW_IF((p[7] & 1) == 0, -1);             /* 奇数 */

        v = __be_to_u64(p, 8);
        THROW_IF(v < (1ULL << 63), -1);
        THROW_IF(__is_prime_u64(v) != 1, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_prime 64-bit failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_prime_64);

static int test_bn_prime_128(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t p[16];
    uint8_t nm1[16];
    uint8_t one[16] = { 0 };
    uint8_t base[16] = { 0 };
    uint8_t out[16];
    int p_len = 0, out_len = 0, i, ret;
    static const unsigned int bases[] = { 2, 3, 5, 7, 11 };

    TRY {
        EXEC(bn_prime(p, sizeof(p), &p_len, 128));
        THROW_IF(p_len != 16, -1);
        THROW_IF((p[0] & 0x80) == 0, -1);
        THROW_IF((p[15] & 1) == 0, -1);

        /* n-1 */
        memcpy(nm1, p, 16);
        for (i = 15; i >= 0; i--) {
            if (nm1[i] > 0) { nm1[i]--; break; }
            nm1[i] = 0xff;
        }
        one[15] = 1;

        /* Fermat: a^(n-1) mod n == 1（配合小素数试除，足以做冒烟验证） */
        for (i = 0; i < (int)(sizeof(bases) / sizeof(bases[0])); i++) {
            memset(base, 0, sizeof(base));
            base[15] = (uint8_t)bases[i];
            EXEC(bn_mod_exp(out, sizeof(out), &out_len, base, sizeof(base),
                            nm1, sizeof(nm1), p, sizeof(p)));
            THROW_IF(out_len != 16, -1);
            THROW_IF(memcmp(out, one, 16) != 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_prime 128-bit failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_prime_128);

static int test_bn_prime_random(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t a[8], b[8];
    int a_len = 0, b_len = 0;
    int ret;

    TRY {
        EXEC(bn_prime(a, sizeof(a), &a_len, 64));
        EXEC(bn_prime(b, sizeof(b), &b_len, 64));
        THROW_IF(a_len != 8 || b_len != 8, -1);
        THROW_IF(memcmp(a, b, 8) == 0, -1);        /* 两次结果不同 */
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_prime randomness check failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_prime_random);

static int test_bn_prime_invalid(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t p[64];
    int p_len = 0;
    int ret;

    TRY {
        test_log_disable_errors();
        /* bits 太小 */
        THROW_IF(bn_prime(p, sizeof(p), &p_len, 8) > 0, -1);
        /* 输出缓冲不足（128 位需要 16 字节） */
        THROW_IF(bn_prime(p, 8, &p_len, 128) > 0, -1);
        /* bits 超上限（4096 以上） */
        THROW_IF(bn_prime(p, sizeof(p), &p_len, 4097) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_prime invalid-input check failed");
    } FINALLY {
        test_log_enable_errors();
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_prime_invalid);

static int test_bn_rand(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t a[8], b[8], c[3];
    int a_len = 0, b_len = 0, c_len = 0;
    int ret;

    TRY {
        /* 64 位、最高位强制、奇数 */
        EXEC(bn_rand(a, sizeof(a), &a_len, 64, 0, 1));
        EXEC(bn_rand(b, sizeof(b), &b_len, 64, 0, 1));
        THROW_IF(a_len != 8 || b_len != 8, -1);
        THROW_IF((a[0] & 0x80) == 0, -1);
        THROW_IF((a[7] & 1) == 0, -1);
        THROW_IF(memcmp(a, b, 8) == 0, -1);

        /* 17 位：最高位 bit16 落在首字节 bit0，其余高位必须为 0 */
        EXEC(bn_rand(c, sizeof(c), &c_len, 17, 0, 0));
        THROW_IF(c_len != 3, -1);
        THROW_IF((c[0] & 0x01) == 0, -1);
        THROW_IF((c[0] & 0xfe) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_rand check failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_bn_rand);

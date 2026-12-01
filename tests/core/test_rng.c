/**
 * @file test_rng.c
 * @Synopsis  CSPRNG 冒烟测试（不可用固定向量；验证接口可用且两次输出不同）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/core/utils/random/rng.h>

static int test_rng_bytes(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t a[64];
    uint8_t b[64];
    int i, nonzero = 0;
    int ret;

    TRY {
        EXEC(rng_bytes(a, sizeof(a)));
        EXEC(rng_bytes(b, sizeof(b)));

        /* 两次输出不应相同（概率上可忽略碰撞） */
        THROW_IF(memcmp(a, b, sizeof(a)) == 0, -1);

        /* 不应为全 0（生成失败时的典型表现） */
        for (i = 0; i < (int)sizeof(a); i++) {
            nonzero |= a[i];
        }
        THROW_IF(nonzero == 0, -1);

        /* len=0 视为成功（no-op） */
        EXEC(rng_bytes(a, 0));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "rng smoke test failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_rng_bytes);

#ifndef __TEST_LOG_H__
#define __TEST_LOG_H__

#include <libobject/core/utils/dbg/debug.h>

static int test_log_saved_levels[MAX_DEBUG_BUSINESS_NUM];
static int test_log_saved_switches[MAX_DEBUG_BUSINESS_NUM];
static int test_log_saved_valid;

/*
 * 负向用例会故意触发 verify/decode 失败，测试期间临时关闭 ERROR 日志，
 * 测试结束后恢复原来的 business 开关和级别（包括命令行 --log-level 的排他设置）。
 */
static inline void test_log_disable_errors(void)
{
    int i;

    if (!test_log_saved_valid) {
        for (i = 0; i < MAX_DEBUG_BUSINESS_NUM; i++) {
            test_log_saved_switches[i] =
                debugger_gp->debug_business[i].business_switch;
            test_log_saved_levels[i] =
                debugger_gp->debug_business[i].business_debug_level;
        }
        test_log_saved_valid = 1;
    }

    debugger_set_all_businesses_level(debugger_gp, 1, DBG_FATAL);
}

static inline void test_log_enable_errors(void)
{
    int i;

    if (!test_log_saved_valid) {
        return;
    }

    for (i = 0; i < MAX_DEBUG_BUSINESS_NUM; i++) {
        debugger_set_business(debugger_gp, i,
                              (uint8_t)test_log_saved_switches[i],
                              (uint8_t)test_log_saved_levels[i]);
    }
    test_log_saved_valid = 0;
}

#endif

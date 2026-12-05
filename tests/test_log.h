#ifndef __TEST_LOG_H__
#define __TEST_LOG_H__

#include <libobject/core/utils/dbg/debug.h>

/*
 * 负向用例会故意触发 verify/decode 失败，测试期间临时关闭 ERROR 日志，
 * 测试结束后恢复；生产代码的日志级别不改变。
 */
static inline void test_log_disable_errors(void)
{
    debugger_set_all_businesses_level(debugger_gp, 1, DBG_FATAL);
}

static inline void test_log_enable_errors(void)
{
    debugger_set_all_businesses_level(debugger_gp, 1, DBG_WIP);
}

#endif

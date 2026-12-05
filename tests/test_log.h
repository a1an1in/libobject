#ifndef __TEST_LOG_H__
#define __TEST_LOG_H__

#include <libobject/core/utils/dbg/debug.h>

/* 负向用例会故意触发 verify/decode 失败，测试期间临时压低日志级别，
 * 避免把预期错误打成 ERROR；生产代码的日志级别不改变。 */
static inline void test_log_expect_errors(void)
{
    debugger_set_all_businesses_level(debugger_gp, 1, DBG_FATAL);
}

static inline void test_log_restore(void)
{
    debugger_set_all_businesses_level(debugger_gp, 1, DBG_WIP);
}

#endif

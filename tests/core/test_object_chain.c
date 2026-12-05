/**
 * @file test_object_chain.c
 * @Synopsis  Object_Chain 创建对象并托管生命周期
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/core/Object_Chain.h>
#include <libobject/core/String.h>
#include <libobject/mockery/mockery.h>
#include "../test_log.h"

static int test_object_chain_new(TEST_ENTRY *entry)
{
    allocator_t *allocator = allocator_get_default_instance();
    Object_Chain *chain = NULL;
    String *str = NULL;
    String *str2 = NULL;
    void *bad = NULL;
    int ret = 0;

    TRY {
        test_log_disable_errors();
        chain = object_new(allocator, "Object_Chain", NULL);
        THROW_IF(chain == NULL, -1);

        str = (String *)chain->new(chain, "String", "hello");
        THROW_IF(str == NULL, -1);
        THROW_IF(strcmp(str->get_cstr(str), "hello") != 0, -1);

        str2 = (String *)chain->new(chain, "String", NULL);
        THROW_IF(str2 == NULL, -1);

        /* 不存在的类必须失败 */
        bad = chain->new(chain, "No_Such_Class", NULL);
        THROW_IF(bad != NULL, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "object chain test failed");
    } FINALLY {
        test_log_enable_errors();
        object_destroy(chain);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_object_chain_new);

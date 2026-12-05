/**
 * @file test_thread.c
 * @Synopsis  Thread 启动、参数传递、join
 */
#include <string.h>
#include <unistd.h>
#include <libobject/core/try.h>
#include <libobject/core/Thread.h>
#include <libobject/mockery/mockery.h>

typedef struct thread_test_ctx_s {
    int count;
} thread_test_ctx_t;

static void *thread_test_increment(void *arg)
{
    thread_test_ctx_t *ctx = (thread_test_ctx_t *)arg;

    ctx->count++;

    return NULL;
}

static int test_thread_start_join(TEST_ENTRY *entry)
{
    allocator_t *allocator = allocator_get_default_instance();
    Thread *thread = NULL;
    thread_test_ctx_t ctx;
    int ret = 0;

    memset(&ctx, 0, sizeof(ctx));

    TRY {
        thread = object_new(allocator, "Thread", NULL);
        THROW_IF(thread == NULL, -1);

        thread->set_start_routine(thread, (void *)thread_test_increment);
        thread->set_start_arg(thread, &ctx);

        EXEC(thread->start(thread));
        thread->join(thread, thread);

        THROW_IF(ctx.count != 1, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "thread start/join test failed");
    } FINALLY {
        object_destroy(thread);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_thread_start_join);

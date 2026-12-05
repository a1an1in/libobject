/**
 * @file test_lock.c
 * @Synopsis  Mutex_Lock 加锁/解锁/trylock
 */
#include <libobject/core/try.h>
#include <libobject/core/Lock.h>
#include <libobject/mockery/mockery.h>

#if (!defined(WINDOWS_USER_MODE))
static int test_lock_mutex(TEST_ENTRY *entry)
{
    allocator_t *allocator = allocator_get_default_instance();
    Lock *lock = NULL;
    int ret = 0;

    TRY {
        lock = object_new(allocator, "Mutex_Lock", NULL);
        THROW_IF(lock == NULL, -1);

        EXEC(lock->lock(lock));

        /* 已加锁时同一线程 trylock 必须失败 */
        THROW_IF(lock->trylock(lock) == 0, -1);

        EXEC(lock->unlock(lock));

        /* 解锁后 trylock 应成功 */
        THROW_IF(lock->trylock(lock) != 0, -1);
        EXEC(lock->unlock(lock));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "mutex lock test failed");
    } FINALLY {
        object_destroy(lock);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_lock_mutex);
#endif

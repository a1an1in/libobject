/**
 * @file test_pipe.c
 * @Synopsis  Pipe 写入/读取（Windows 匿名管道）
 */
#include <stdio.h>
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/core/io/Pipe.h>
#include <libobject/mockery/mockery.h>

#if (defined(WINDOWS_USER_MODE))

static int test_pipe_write_read(TEST_ENTRY *entry)
{
    allocator_t *allocator = allocator_get_default_instance();
    Pipe *pipe = NULL;
    const char *content = "hello world";
    char buffer[64] = {0};
    int len, ret = 0;

    TRY {
        pipe = (Pipe *)object_new(allocator, "Windows_Pipe", NULL);
        THROW_IF(pipe == NULL, -1);
        EXEC(pipe->init(pipe));

        len = (int)strlen(content);
        THROW_IF(pipe->write(pipe, (void *)content, len) != len, -1);
        THROW_IF(pipe->read(pipe, buffer, sizeof(buffer) - 1) != len, -1);
        THROW_IF(strcmp(buffer, content) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "pipe write/read test failed");
    } FINALLY {
        object_destroy(pipe);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_pipe_write_read);

#endif

/**
 * @file test_file.c
 * @Synopsis  File 打开、读写、seek、truncate、存在性判断
 */
#include <stdio.h>
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/core/io/File.h>
#include <libobject/core/io/file_system_api.h>
#include <libobject/mockery/mockery.h>
#include "../test_log.h"

#define TEST_FILE_RW_PATH      "./tests/core/res/test_file_rw.txt"
#define TEST_FILE_SEEK_PATH    "./tests/core/res/test_file_seek.txt"
#define TEST_FILE_MISSING_PATH "./tests/core/res/test_file_missing.txt"

static int test_prepare_dir(void)
{
    return fs_mkdir("./tests/core/res", 0777);
}

static int test_file_write_read(TEST_ENTRY *entry)
{
    allocator_t *allocator = allocator_get_default_instance();
    File *file = NULL;
    const char *content = "hello world";
    char buf[64] = {0};
    int len, ret = 0;

    TRY {
        EXEC(test_prepare_dir());
        remove(TEST_FILE_RW_PATH);

        file = (File *)object_new(allocator, "File", NULL);
        THROW_IF(file == NULL, -1);

        EXEC(file->open(file, TEST_FILE_RW_PATH, "w+"));
        len = (int)strlen(content);
        THROW_IF(file->write(file, (void *)content, len) != len, -1);
        EXEC(file->close(file));

        EXEC(file->open(file, TEST_FILE_RW_PATH, "r"));
        THROW_IF(file->is_exist(file, TEST_FILE_RW_PATH) != 1, -1);
        THROW_IF(file->get_size(file) != len, -1);
        THROW_IF(file->read(file, buf, sizeof(buf) - 1) != len, -1);
        THROW_IF(memcmp(buf, content, len) != 0, -1);
        EXEC(file->close(file));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "file write/read test failed");
    } FINALLY {
        if (file != NULL) {
            file->close(file);
            object_destroy(file);
        }
        remove(TEST_FILE_RW_PATH);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_file_write_read);

static int test_file_seek_truncate(TEST_ENTRY *entry)
{
    allocator_t *allocator = allocator_get_default_instance();
    File *file = NULL;
    const char *digits = "0123456789";
    char buf[16] = {0};
    int ret = 0;

    TRY {
        EXEC(test_prepare_dir());
        remove(TEST_FILE_SEEK_PATH);

        file = (File *)object_new(allocator, "File", NULL);
        THROW_IF(file == NULL, -1);

        EXEC(file->open(file, TEST_FILE_SEEK_PATH, "w+"));
        THROW_IF(file->write(file, (void *)digits, 10) != 10, -1);
        EXEC(file->close(file));

        EXEC(file->open(file, TEST_FILE_SEEK_PATH, "r+"));
        EXEC(file->seek(file, 4, SEEK_SET));
        THROW_IF(file->read(file, buf, 6) != 6, -1);
        THROW_IF(memcmp(buf, "456789", 6) != 0, -1);

        EXEC(file->seek(file, 0, SEEK_SET));
        EXEC(file->truncate(file, 4));
        THROW_IF(file->get_size(file) != 4, -1);

        EXEC(file->seek(file, 0, SEEK_SET));
        memset(buf, 0, sizeof(buf));
        THROW_IF(file->read(file, buf, sizeof(buf)) != 4, -1);
        THROW_IF(memcmp(buf, "0123", 4) != 0, -1);
        EXEC(file->close(file));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "file seek/truncate test failed");
    } FINALLY {
        if (file != NULL) {
            file->close(file);
            object_destroy(file);
        }
        remove(TEST_FILE_SEEK_PATH);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_file_seek_truncate);

static int test_file_exist_and_open_missing(TEST_ENTRY *entry)
{
    allocator_t *allocator = allocator_get_default_instance();
    File *file = NULL;
    int ret = 0, open_ret;

    TRY {
        EXEC(test_prepare_dir());
        remove(TEST_FILE_MISSING_PATH);

        file = (File *)object_new(allocator, "File", NULL);
        THROW_IF(file == NULL, -1);

        THROW_IF(file->is_exist(file, TEST_FILE_MISSING_PATH) != 0, -1);

        test_log_disable_errors();
        open_ret = file->open(file, TEST_FILE_MISSING_PATH, "r");
        test_log_enable_errors();
        THROW_IF(open_ret != -1, -1);

        EXEC(file->open(file, TEST_FILE_MISSING_PATH, "w+"));
        EXEC(file->close(file));
        THROW_IF(file->is_exist(file, TEST_FILE_MISSING_PATH) != 1, -1);

        remove(TEST_FILE_MISSING_PATH);
        THROW_IF(file->is_exist(file, TEST_FILE_MISSING_PATH) != 0, -1);
    } CATCH (ret) {
        test_log_enable_errors();
        dbg_str(DBG_ERROR, "file exist/open-missing test failed");
    } FINALLY {
        if (file != NULL) {
            file->close(file);
            object_destroy(file);
        }
        remove(TEST_FILE_MISSING_PATH);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_file_exist_and_open_missing);

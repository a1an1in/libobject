/**
 * @file test_ssh_keyfile.c
 * @Synopsis  未加密 OpenSSH Ed25519 私钥解析测试
 */
#include <stdio.h>
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_keyfile.h>
#include <libobject/crypto/ed25519.h>
#include "../test_log.h"

static const char *g_pem =
    "-----BEGIN OPENSSH PRIVATE KEY-----\n"
    "b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAAAMwAAAAtzc2gtZW\n"
    "QyNTUxOQAAACC0Bx7dUtGfD3iRfH8+hMdSJ4FDSszDGfVsIcY3tc2auAAAAJjDEixFwxIs\n"
    "RQAAAAtzc2gtZWQyNTUxOQAAACC0Bx7dUtGfD3iRfH8+hMdSJ4FDSszDGfVsIcY3tc2auA\n"
    "AAAECViujm3IFhCxj1X06MWZCZdhdrYftEVATgK/OuXqvq8rQHHt1S0Z8PeJF8fz6Ex1In\n"
    "gUNKzMMZ9Wwhxje1zZq4AAAADmxpYm9iamVjdC10ZXN0AQIDBAUGBw==\n"
    "-----END OPENSSH PRIVATE KEY-----\n";

#define KEYFILE_TMP "test_ssh_keyfile.tmp"

static int keyfile_write_file(const char *path, const char *data)
{
    FILE *fp = fopen(path, "wb");
    size_t len = strlen(data);

    if (fp == NULL) {
        return -1;
    }
    if (fwrite(data, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    fclose(fp);

    return 1;
}

static int test_ssh_keyfile_ed25519(TEST_ENTRY *entry, void *argc, void *argv)
{
    ssh_private_key_t key;
    uint8_t pub[32];
    int ret = 0;

    TRY {
        EXEC(keyfile_write_file(KEYFILE_TMP, g_pem));
        EXEC(ssh_keyfile_load(KEYFILE_TMP, &key));

        THROW_IF(strcmp(key.type, "ssh-ed25519") != 0, -1);
        THROW_IF(key.pub_len != 32 || key.priv_len != 64, -1);
        THROW_IF(key.pub_blob_len <= 0, -1);
        THROW_IF(memcmp(key.priv + 32, key.pub, 32) != 0, -1);

        /* 私钥里的 seed 必须能推出同一个公钥 */
        EXEC(ed25519_pubkey_from_seed(pub, key.priv));
        THROW_IF(memcmp(pub, key.pub, 32) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh keyfile ed25519 test failed");
    }

    remove(KEYFILE_TMP);

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_keyfile_ed25519);

static int test_ssh_keyfile_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    ssh_private_key_t key;
    int ret = 0;

    TRY {
        test_log_disable_errors();
        /* 不存在的文件 */
        THROW_IF(ssh_keyfile_load("no-such-key-file", &key) > 0, -1);

        /* 截断的 PEM */
        {
            const char *bad = "-----BEGIN OPENSSH PRIVATE KEY-----\nAAAA\n";
            FILE *fp = fopen(KEYFILE_TMP, "wb");
            THROW_IF(fp == NULL, -1);
            fwrite(bad, 1, strlen(bad), fp);
            fclose(fp);
        }
        THROW_IF(ssh_keyfile_load(KEYFILE_TMP, &key) > 0, -1);

        /* 非 PEM 内容 */
        EXEC(keyfile_write_file(KEYFILE_TMP, "not a key\n"));
        THROW_IF(ssh_keyfile_load(KEYFILE_TMP, &key) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh keyfile negative test failed");
    } FINALLY {
        test_log_enable_errors();
    }

    remove(KEYFILE_TMP);

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_keyfile_negative);

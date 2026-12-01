/**
 * @file test_ssh_algo.c
 * @Synopsis  SSH 算法名列表协商测试
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_algo.h>

static int test_ssh_algo(TEST_ENTRY *entry, void *argc, void *argv)
{
    char out[64];
    int ret = 0;

    TRY {
        /* 按客户端顺序取第一个交集 */
        EXEC(ret = ssh_choose_algo("a,b,c", "c,b", out, sizeof(out)));
        THROW_IF(ret != 1 || strcmp(out, "b") != 0, -1);

        EXEC(ret = ssh_choose_algo("curve25519-sha256,ecdh-sha2-nistp256",
                                   "ecdh-sha2-nistp256,curve25519-sha256",
                                   out, sizeof(out)));
        THROW_IF(ret != 1 || strcmp(out, "curve25519-sha256") != 0, -1);

        /* 单元素 */
        EXEC(ret = ssh_choose_algo("aes128-ctr", "aes128-ctr,3des-cbc", out, sizeof(out)));
        THROW_IF(ret != 1 || strcmp(out, "aes128-ctr") != 0, -1);

        /* 无交集 */
        THROW_IF(ssh_choose_algo("a,b", "c,d", out, sizeof(out)) != 0, -1);

        /* 空列表 */
        THROW_IF(ssh_choose_algo("", "a", out, sizeof(out)) != 0, -1);
        THROW_IF(ssh_choose_algo("a", "", out, sizeof(out)) != 0, -1);

        /* 前缀相同但名称不同，不能误匹配 */
        THROW_IF(ssh_choose_algo("aes128", "aes128-ctr", out, sizeof(out)) != 0, -1);
        THROW_IF(ssh_choose_algo("aes128-ctr", "aes128", out, sizeof(out)) != 0, -1);

        /* 输出缓冲不足 */
        THROW_IF(ssh_choose_algo("abcdef", "abcdef", out, 3) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh algo negotiation failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_algo);

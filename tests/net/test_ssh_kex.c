/**
 * @file test_ssh_kex.c
 * @Synopsis  SSH KEXINIT payload 编解码测试（RFC 4253 §7.1）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_kex.h>
#include "../test_log.h"

static int kexinit_fill(ssh_kexinit_t *k)
{
    int i;

    memset(k, 0, sizeof(*k));
    for (i = 0; i < 16; i++) {
        k->cookie[i] = (uint8_t)i;
    }
    strcpy(k->kex, "curve25519-sha256,diffie-hellman-group14-sha256");
    strcpy(k->hostkey, "ssh-ed25519,rsa-sha2-256");
    strcpy(k->enc_c2s, "aes128-ctr,aes256-ctr");
    strcpy(k->enc_s2c, "aes128-ctr,aes256-ctr");
    strcpy(k->mac_c2s, "hmac-sha2-256");
    strcpy(k->mac_s2c, "hmac-sha2-256");
    strcpy(k->comp_c2s, "none");
    strcpy(k->comp_s2c, "none");
    strcpy(k->lang_c2s, "");
    strcpy(k->lang_s2c, "");
    k->first_kex_packet_follows = 1;
    k->reserved = 0;

    return 1;
}

static int test_ssh_kexinit_roundtrip(TEST_ENTRY *entry, void *argc, void *argv)
{
    ssh_kexinit_t in, out;
    uint8_t buf[1024];
    int buf_len = 0;
    int ret = 0;

    TRY {
        kexinit_fill(&in);

        EXEC(ssh_kexinit_encode(buf, sizeof(buf), &buf_len, &in));
        THROW_IF(buf_len <= 0 || buf_len > (int)sizeof(buf), -1);

        EXEC(ssh_kexinit_decode(buf, buf_len, &out));

        THROW_IF(memcmp(in.cookie, out.cookie, 16) != 0, -1);
        THROW_IF(strcmp(in.kex, out.kex) != 0, -1);
        THROW_IF(strcmp(in.hostkey, out.hostkey) != 0, -1);
        THROW_IF(strcmp(in.enc_c2s, out.enc_c2s) != 0, -1);
        THROW_IF(strcmp(in.enc_s2c, out.enc_s2c) != 0, -1);
        THROW_IF(strcmp(in.mac_c2s, out.mac_c2s) != 0, -1);
        THROW_IF(strcmp(in.mac_s2c, out.mac_s2c) != 0, -1);
        THROW_IF(strcmp(in.comp_c2s, out.comp_c2s) != 0, -1);
        THROW_IF(strcmp(in.comp_s2c, out.comp_s2c) != 0, -1);
        THROW_IF(strcmp(in.lang_c2s, out.lang_c2s) != 0, -1);
        THROW_IF(strcmp(in.lang_s2c, out.lang_s2c) != 0, -1);
        THROW_IF(in.first_kex_packet_follows != out.first_kex_packet_follows, -1);
        THROW_IF(in.reserved != out.reserved, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "kexinit roundtrip failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_kexinit_roundtrip);

static int test_ssh_kexinit_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    ssh_kexinit_t in, out;
    uint8_t buf[1024];
    int buf_len = 0;
    int ret;

    TRY {
        test_log_disable_errors();
        kexinit_fill(&in);

        /* 编码缓冲不足 */
        THROW_IF(ssh_kexinit_encode(buf, 8, &buf_len, &in) > 0, -1);

        EXEC(ssh_kexinit_encode(buf, sizeof(buf), &buf_len, &in));

        /* 截断 */
        THROW_IF(ssh_kexinit_decode(buf, buf_len - 1, &out) > 0, -1);

        /* 尾部多余字节 */
        buf[buf_len] = 0;
        THROW_IF(ssh_kexinit_decode(buf, buf_len + 1, &out) > 0, -1);

        /* name-list 超长（手工构造：把 kex 的 length 改成超过缓冲） */
        {
            uint8_t bad[64];

            memset(bad, 0, sizeof(bad));
            /* cookie(16) + kex length(4) 标成 200，但实际数据不足 */
            bad[16] = 0;
            bad[17] = 0;
            bad[18] = 0;
            bad[19] = 200;
            THROW_IF(ssh_kexinit_decode(bad, sizeof(bad), &out) > 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "kexinit negative case failed");
    } FINALLY {
        test_log_enable_errors();
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_kexinit_negative);

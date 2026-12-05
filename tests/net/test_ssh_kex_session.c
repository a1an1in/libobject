/**
 * @file test_ssh_kex_session.c
 * @Synopsis  banner / KEXINIT 协商 / ECDH 报文编解码测试
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_banner.h>
#include <libobject/net/ssh/ssh_kex.h>
#include "../test_log.h"

static int test_ssh_banner(TEST_ENTRY *entry, void *argc, void *argv)
{
    char out[128];
    char version[64];
    uint8_t in[128];
    int n, consumed = 0, ret = 0;

    TRY {
        n = ssh_banner_format(out, sizeof(out), "libobject");
        THROW_IF(n != (int)strlen("SSH-2.0-libobject\r\n"), -1);
        THROW_IF(strcmp(out, "SSH-2.0-libobject\r\n") != 0, -1);

        /* 前置注释行 + CRLF */
        memcpy(in, "hello\r\nSSH-2.0-OpenSSH_9.6\r\nrest", 30);
        n = ssh_banner_parse(in, 30, version, sizeof(version), &consumed);
        THROW_IF(n != (int)strlen("SSH-2.0-OpenSSH_9.6"), -1);
        THROW_IF(strcmp(version, "SSH-2.0-OpenSSH_9.6") != 0, -1);
        THROW_IF(consumed != 7 + 21, -1);

        /* 数据不完整 -> 0 */
        THROW_IF(ssh_banner_parse((const uint8_t *)"SSH-2.0-x", 9,
                                  version, sizeof(version), &consumed) != 0, -1);

        /* 非 SSH-2.0/1.99 -> 负值 */
        /* 非 SSH-2.0/1.99 -> 负值 */
        THROW_IF(ssh_banner_parse((const uint8_t *)"SSH-1.5-x\r\n", 11,
                                  version, sizeof(version), &consumed) > 0, -1);

        /* 输出缓冲不足 */
        THROW_IF(ssh_banner_parse((const uint8_t *)"SSH-2.0-abcdef\r\n", 16,
                                  version, 4, &consumed) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh banner failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_banner);

static void kex_session_fill_kexinit(ssh_kexinit_t *k, const char *kex, const char *hostkey,
                           const char *enc, const char *mac)
{
    memset(k, 0, sizeof(*k));
    strcpy(k->kex, kex);
    strcpy(k->hostkey, hostkey);
    strcpy(k->enc_c2s, enc);
    strcpy(k->enc_s2c, enc);
    strcpy(k->mac_c2s, mac);
    strcpy(k->mac_s2c, mac);
    strcpy(k->comp_c2s, "none");
    strcpy(k->comp_s2c, "none");
}

static int test_ssh_kex_negotiate(TEST_ENTRY *entry, void *argc, void *argv)
{
    ssh_kexinit_t c, s;
    ssh_kex_negotiated_t n;
    int ret = 0;

    TRY {
        test_log_disable_errors();
        /* 两边顺序不同：按客户端顺序选择 */
        kex_session_fill_kexinit(&c,
            "curve25519-sha256,diffie-hellman-group14-sha256",
            "ssh-ed25519,rsa-sha2-256",
            "aes128-ctr,aes256-ctr",
            "hmac-sha2-256");
        kex_session_fill_kexinit(&s,
            "diffie-hellman-group14-sha256,curve25519-sha256",
            "rsa-sha2-256,ssh-ed25519",
            "aes256-ctr,aes128-ctr",
            "hmac-sha2-256");

        EXEC(ssh_kex_negotiate(&c, &s, &n));
        THROW_IF(strcmp(n.kex, "curve25519-sha256") != 0, -1);
        THROW_IF(strcmp(n.hostkey, "ssh-ed25519") != 0, -1);
        THROW_IF(strcmp(n.enc_c2s, "aes128-ctr") != 0, -1);
        THROW_IF(strcmp(n.enc_s2c, "aes128-ctr") != 0, -1);
        THROW_IF(strcmp(n.mac_c2s, "hmac-sha2-256") != 0, -1);
        THROW_IF(strcmp(n.comp_c2s, "none") != 0, -1);

        /* 无交集 */
        kex_session_fill_kexinit(&c, "kex-x", "ssh-ed25519", "aes128-ctr", "hmac-sha2-256");
        kex_session_fill_kexinit(&s, "kex-y", "ssh-ed25519", "aes128-ctr", "hmac-sha2-256");
        THROW_IF(ssh_kex_negotiate(&c, &s, &n) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh kex negotiate failed");
    } FINALLY {
        test_log_enable_errors();
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_kex_negotiate);

static int test_ssh_ecdh_payload(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t q_c[32], q_c_out[32], q_s[32], q_s_out[32];
    uint8_t k_s[40], k_s_out[64], sig[64], sig_out[128];
    uint8_t buf[256];
    int buf_len = 0, k_s_out_len = 0, sig_out_len = 0;
    int i, ret = 0;

    TRY {
        test_log_disable_errors();
        for (i = 0; i < 32; i++) {
            q_c[i] = (uint8_t)i;
            q_s[i] = (uint8_t)(0x80 + i);
        }
        for (i = 0; i < 40; i++) {
            k_s[i] = (uint8_t)(0x40 + i);
        }
        for (i = 0; i < 64; i++) {
            sig[i] = (uint8_t)(0xc0 + i);
        }

        /* INIT 往返 */
        EXEC(ssh_kex_ecdh_init_encode(buf, sizeof(buf), &buf_len, q_c));
        EXEC(ssh_kex_ecdh_init_decode(buf, buf_len, q_c_out));
        THROW_IF(memcmp(q_c, q_c_out, 32) != 0, -1);

        /* REPLY 往返 */
        EXEC(ssh_kex_ecdh_reply_encode(buf, sizeof(buf), &buf_len,
                                       k_s, sizeof(k_s), q_s, sig, sizeof(sig)));
        EXEC(ssh_kex_ecdh_reply_decode(buf, buf_len,
                                       k_s_out, sizeof(k_s_out), &k_s_out_len,
                                       q_s_out, sig_out, sizeof(sig_out), &sig_out_len));
        THROW_IF(k_s_out_len != (int)sizeof(k_s), -1);
        THROW_IF(memcmp(k_s, k_s_out, sizeof(k_s)) != 0, -1);
        THROW_IF(memcmp(q_s, q_s_out, 32) != 0, -1);
        THROW_IF(sig_out_len != (int)sizeof(sig), -1);
        THROW_IF(memcmp(sig, sig_out, sizeof(sig)) != 0, -1);

        /* 截断必须失败 */
        THROW_IF(ssh_kex_ecdh_init_decode(buf, 0, q_c_out) > 0, -1);
        THROW_IF(ssh_kex_ecdh_reply_decode(buf, buf_len - 1,
                                           k_s_out, sizeof(k_s_out), &k_s_out_len,
                                           q_s_out, sig_out, sizeof(sig_out),
                                           &sig_out_len) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh ecdh payload failed");
    } FINALLY {
        test_log_enable_errors();
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_ecdh_payload);

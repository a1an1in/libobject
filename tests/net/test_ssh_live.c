/**
 * @file test_ssh_live.c
 * @Synopsis  与真实 OpenSSH 的传输层互通测试（默认跳过）
 *
 * 环境变量：
 *   LIBOBJECT_SSH_HOST  目标主机（必须设置，否则跳过）
 *   LIBOBJECT_SSH_PORT  端口（默认 22）
 *
 * 完成 banner -> KEX -> NEWKEYS -> SERVICE_REQUEST ssh-userauth，
 * 收到 SERVICE_ACCEPT 即认为 M1 传输层互通成功（不做认证）。
 */
#include <stdlib.h>
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/concurrent/net/api.h>
#include <libobject/concurrent/net/Client.h>
#include <libobject/net/ssh/ssh_transport.h>
#include <libobject/net/ssh/ssh_kex_session.h>
#include <libobject/net/ssh/ssh_auth.h>
#include <libobject/net/ssh/ssh_channel.h>
#include <libobject/net/ssh/ssh_keyfile.h>
#include <libobject/net/ssh/ssh_wire.h>

typedef struct live_out_s {
    char out[4096];
    int out_len;
    char err[2048];
    int err_len;
} live_out_t;

static int live_on_stdout(void *ctx, const uint8_t *data, int len)
{
    live_out_t *o = (live_out_t *)ctx;

    if (o->out_len + len >= (int)sizeof(o->out)) {
        return -1;
    }
    memcpy(o->out + o->out_len, data, (size_t)len);
    o->out_len += len;
    o->out[o->out_len] = '\0';

    return 1;
}

static int live_on_stderr(void *ctx, const uint8_t *data, int len)
{
    live_out_t *o = (live_out_t *)ctx;

    if (o->err_len + len >= (int)sizeof(o->err)) {
        return -1;
    }
    memcpy(o->err + o->err_len, data, (size_t)len);
    o->err_len += len;
    o->err[o->err_len] = '\0';

    return 1;
}

static int live_sock_write(void *ctx, const uint8_t *buf, int len)
{
    Client *client = (Client *)ctx;
    ssize_t n = client->send(client, buf, (size_t)len, 0);

    return n <= 0 ? -1 : (int)n;
}

static int live_sock_read(void *ctx, uint8_t *buf, int len)
{
    Client *client = (Client *)ctx;
    ssize_t n = client->recv(client, buf, (size_t)len, 0);

    return n <= 0 ? -1 : (int)n;
}

static int test_ssh_live(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    const char *host = getenv("LIBOBJECT_SSH_HOST");
    const char *port = getenv("LIBOBJECT_SSH_PORT");
    Client *conn = NULL;
    ssh_transport_t t;
    const char *user = getenv("LIBOBJECT_SSH_USER");
    const char *password = getenv("LIBOBJECT_SSH_PASSWORD");
    const char *key_path = getenv("LIBOBJECT_SSH_KEY");
    char methods[256] = {0};
    live_out_t out;
    ssh_channel_t ch;
    int authed = 0;
    int ret = 0;

    if (host == NULL) {
        dbg_str(DBG_INFO, "ssh live test skipped (LIBOBJECT_SSH_HOST not set)");
        return 1;
    }
    if (port == NULL) {
        port = "22";
    }

    memset(&t, 0, sizeof(t));

    TRY {
        conn = (Client *)client(allocator, CLIENT_TYPE_INET_TCP, NULL, NULL);
        THROW_IF(conn == NULL, -1);
        EXEC(client_connect(conn, (char *)host, (char *)port));

        EXEC(ssh_transport_init(&t, live_sock_write, live_sock_read, conn,
                                "libobject", NULL));
        EXEC(ssh_transport_exchange_banner(&t));
        EXEC(ssh_kex_session_run(&t));

        dbg_str(DBG_INFO, "ssh live: server '%s', kex '%s', hostkey '%s', "
                "enc '%s', mac '%s'", t.v_s, t.negotiated.kex,
                t.negotiated.hostkey, t.negotiated.enc_c2s,
                t.negotiated.mac_c2s);

        EXEC(ssh_auth_request_service(&t));
        dbg_str(DBG_INFO, "ssh live: ssh-userauth accepted");

        if (user != NULL) {
            EXEC(ssh_auth_none(&t, user, methods, sizeof(methods)));
            dbg_str(DBG_INFO, "ssh live: auth methods '%s'", methods);

            if (key_path != NULL) {
                ssh_private_key_t key;

                EXEC(ssh_keyfile_load(key_path, &key));
                EXEC(ssh_auth_publickey(&t, user, &key));
                authed = 1;
                dbg_str(DBG_INFO, "ssh live: publickey auth ok (user '%s')",
                        user);
            } else if (password != NULL) {
                EXEC(ssh_auth_password(&t, user, password));
                authed = 1;
                dbg_str(DBG_INFO, "ssh live: password auth ok (user '%s')",
                        user);
            }

            if (authed) {
                memset(&out, 0, sizeof(out));
                EXEC(ssh_channel_open_session(&ch, &t));
                ch.on_stdout = live_on_stdout;
                ch.on_stderr = live_on_stderr;
                ch.ctx = &out;

                EXEC(ssh_channel_exec(&ch, "echo hello-ssh; "
                                           "echo err-ssh >&2; exit 7"));
                EXEC(ssh_channel_run(&ch));

                THROW_IF(strstr(out.out, "hello-ssh") == NULL, -1);
                THROW_IF(strstr(out.err, "err-ssh") == NULL, -1);
                THROW_IF(!ch.got_exit_status || ch.exit_status != 7, -1);

                dbg_str(DBG_INFO, "ssh live: exec ok, stdout='%s', stderr='%s', "
                        "exit=%d", out.out, out.err, ch.exit_status);
            }
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh live test failed");
    } FINALLY {
        ssh_transport_deinit(&t);
        if (conn != NULL) {
            client_destroy(conn);
        }
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_live);

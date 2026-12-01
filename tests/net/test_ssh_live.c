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
#include <libobject/net/ssh/ssh_wire.h>

static int __sock_write(void *ctx, const uint8_t *buf, int len)
{
    Client *client = (Client *)ctx;
    ssize_t n = client->send(client, buf, (size_t)len, 0);

    return n <= 0 ? -1 : (int)n;
}

static int __sock_read(void *ctx, uint8_t *buf, int len)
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
    uint8_t body[64], reply[128];
    uint8_t msg_type = 0;
    int body_len = 0, reply_len = 0;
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

        EXEC(ssh_transport_init(&t, __sock_write, __sock_read, conn,
                                "libobject", NULL));
        EXEC(ssh_transport_exchange_banner(&t));
        EXEC(ssh_kex_session_run(&t));

        dbg_str(DBG_INFO, "ssh live: server '%s', kex '%s', hostkey '%s', "
                "enc '%s', mac '%s'", t.v_s, t.negotiated.kex,
                t.negotiated.hostkey, t.negotiated.enc_c2s,
                t.negotiated.mac_c2s);

        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len,
                                  "ssh-userauth"));
        EXEC(ssh_transport_send_packet(&t, SSH_MSG_SERVICE_REQUEST,
                                       body, body_len));

        EXEC(ssh_transport_recv_packet(&t, &msg_type, reply, sizeof(reply),
                                       &reply_len));
        THROW_IF(msg_type != SSH_MSG_SERVICE_ACCEPT, -1);
        THROW_IF(reply_len != body_len, -1);
        THROW_IF(memcmp(reply, body, (size_t)reply_len) != 0, -1);

        dbg_str(DBG_INFO, "ssh live: ssh-userauth accepted");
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

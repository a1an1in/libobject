/**
 * @file Client.c
 * @Synopsis  SSH 客户端门面：连接、密码认证、exec（Obj 类）
 */

#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/Client.h>
#include <libobject/net/ssh/ssh_kex_session.h>
#include <libobject/net/ssh/ssh_auth.h>
#include <libobject/net/ssh/ssh_keyfile.h>
#include <libobject/concurrent/net/Client.h>

static int ssh_client_write(void *ctx, const uint8_t *buf, int len)
{
    Client *conn = (Client *)ctx;
    ssize_t n = conn->send(conn, buf, (size_t)len, 0);

    return n <= 0 ? -1 : (int)n;
}

static int ssh_client_read(void *ctx, uint8_t *buf, int len)
{
    Client *conn = (Client *)ctx;
    ssize_t n = conn->recv(conn, buf, (size_t)len, 0);

    return n <= 0 ? -1 : (int)n;
}

static void __close(SSH_Client *client)
{
    if (client == NULL) {
        return;
    }

    if (client->channel.opened && !client->channel.closed) {
        ssh_channel_close(&client->channel);
    }
    if (client->conn != NULL) {
        ssh_transport_deinit(&client->transport);
        object_destroy(client->conn);
        client->conn = NULL;
    }

    memset(&client->transport, 0, sizeof(client->transport));
    memset(&client->channel, 0, sizeof(client->channel));
    client->state = SSH_CLIENT_STATE_INIT;
}

static int __construct(SSH_Client *client, char *init_str)
{
    memset(&client->transport, 0, sizeof(client->transport));
    memset(&client->channel, 0, sizeof(client->channel));
    client->conn = NULL;
    client->state = SSH_CLIENT_STATE_INIT;

    return 0;
}

static int __deconstruct(SSH_Client *client)
{
    __close(client);

    return 0;
}

static int __connect(SSH_Client *client, const char *host, const char *service)
{
    allocator_t *allocator = client->parent.allocator;
    Client *conn = NULL;
    int ret = 0;

    TRY {
        THROW_IF(host == NULL || service == NULL, -1);

        if (client->state != SSH_CLIENT_STATE_INIT) {
            __close(client);
        }

        conn = object_new(allocator, "Inet_Tcp_Client", NULL);
        THROW_IF(conn == NULL, -1);
        client->conn = conn;

        EXEC(conn->connect(conn, (char *)host, (char *)service));

        EXEC(ssh_transport_init(&client->transport,
                                ssh_client_write, ssh_client_read, conn,
                                "libobject", NULL));
        EXEC(ssh_transport_exchange_banner(&client->transport));
        EXEC(ssh_kex_session_run(&client->transport));
        EXEC(ssh_auth_request_service(&client->transport));

        client->state = SSH_CLIENT_STATE_CONNECTED;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh client: connect '%s:%s' failed", host, service);
        __close(client);
    }

    return ret;
}

static int __auth_password(SSH_Client *client, const char *user,
                           const char *password)
{
    char methods[256] = {0};
    int ret = 0;

    TRY {
        THROW_IF(client->state < SSH_CLIENT_STATE_CONNECTED, -1);
        THROW_IF(user == NULL || password == NULL, -1);

        EXEC(ssh_auth_none(&client->transport, user, methods, sizeof(methods)));
        dbg_str(DBG_DETAIL, "ssh client: auth methods '%s'", methods);

        EXEC(ssh_auth_password(&client->transport, user, password));
        client->state = SSH_CLIENT_STATE_AUTHED;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh client: password auth failed");
    }

    return ret;
}

static int __auth_publickey(SSH_Client *client, const char *user,
                            const char *key_path)
{
    ssh_private_key_t key;
    int ret = 0;

    TRY {
        THROW_IF(client->state < SSH_CLIENT_STATE_CONNECTED, -1);
        THROW_IF(user == NULL || key_path == NULL, -1);

        EXEC(ssh_keyfile_load(key_path, &key));
        EXEC(ssh_auth_publickey(&client->transport, user, &key));
        client->state = SSH_CLIENT_STATE_AUTHED;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh client: publickey auth failed");
    }

    return ret;
}

static int __exec(SSH_Client *client, const char *command,
                  int (*on_stdout)(void *, const uint8_t *, int),
                  int (*on_stderr)(void *, const uint8_t *, int),
                  void *ctx, int *exit_status)
{
    int ret = 0;

    TRY {
        THROW_IF(client->state < SSH_CLIENT_STATE_AUTHED, -1);
        THROW_IF(command == NULL, -1);

        memset(&client->channel, 0, sizeof(client->channel));
        EXEC(ssh_channel_open_session(&client->channel, &client->transport));

        client->channel.on_stdout = on_stdout;
        client->channel.on_stderr = on_stderr;
        client->channel.ctx = ctx;

        EXEC(ssh_channel_exec(&client->channel, command));
        EXEC(ssh_channel_run(&client->channel));

        if (exit_status != NULL) {
            *exit_status = client->channel.got_exit_status ?
                           client->channel.exit_status : -1;
        }
        ssh_channel_close(&client->channel);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh client: exec failed");
    }

    return ret;
}

static class_info_entry_t client_class_info[] = {
    Init_Obj___Entry(0, Obj, parent),
    Init_Nfunc_Entry(1, SSH_Client, construct, __construct),
    Init_Nfunc_Entry(2, SSH_Client, deconstruct, __deconstruct),
    Init_Vfunc_Entry(3, SSH_Client, connect, __connect),
    Init_Vfunc_Entry(4, SSH_Client, auth_password, __auth_password),
    Init_Vfunc_Entry(5, SSH_Client, auth_publickey, __auth_publickey),
    Init_Vfunc_Entry(6, SSH_Client, exec, __exec),
    Init_Vfunc_Entry(7, SSH_Client, close, __close),
    Init_End___Entry(8, SSH_Client),
};
REGISTER_CLASS(SSH_Client, client_class_info);

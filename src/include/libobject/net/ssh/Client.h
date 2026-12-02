#ifndef __SSH_CLIENT_H__
#define __SSH_CLIENT_H__

#include <stdio.h>
#include <libobject/core/Obj.h>
#include <libobject/net/ssh/ssh_transport.h>
#include <libobject/net/ssh/ssh_channel.h>

/*
 * 对外 SSH 客户端类（Obj 门面）：
 *   connect            TCP + banner + KEX + NEWKEYS + ssh-userauth 服务
 *   auth_password      密码认证
 *   exec               打开 session 通道、执行命令、流式回调 stdout/stderr
 *   close              关闭通道 / 会话 / 连接
 *
 * 典型用法：
 *   c = object_new(alloc, "SSH_Client", NULL);
 *   c->connect(c, host, port);
 *   c->auth_password(c, user, password);
 *   c->exec(c, cmd, on_out, on_err, ctx, &status);
 *   object_destroy(c);
 */

#define SSH_CLIENT_STATE_INIT      0
#define SSH_CLIENT_STATE_CONNECTED 1
#define SSH_CLIENT_STATE_AUTHED    2

typedef struct SSH_Client_s SSH_Client;

struct SSH_Client_s {
    Obj parent;

    int (*construct)(SSH_Client *, char *);
    int (*deconstruct)(SSH_Client *);

    /*virtual methods reimplement*/
    int (*set)(SSH_Client *, char *attrib, void *value);
    void *(*get)(SSH_Client *, char *attrib);
    char *(*to_json)(SSH_Client *);

    int (*connect)(SSH_Client *, const char *host, const char *service);
    int (*auth_password)(SSH_Client *, const char *user, const char *password);
    int (*auth_publickey)(SSH_Client *, const char *user, const char *key_path);
    int (*exec)(SSH_Client *, const char *command,
                int (*on_stdout)(void *, const uint8_t *, int),
                int (*on_stderr)(void *, const uint8_t *, int),
                void *ctx, int *exit_status);
    void (*close)(SSH_Client *);

    /* attribs */
    void *conn;                 /* Client *（Inet_Tcp_Client） */
    ssh_transport_t transport;
    ssh_channel_t channel;
    int state;
};

#endif

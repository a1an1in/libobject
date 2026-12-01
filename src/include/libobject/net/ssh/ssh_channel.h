#ifndef __LIBOBJECT_NET_SSH_CHANNEL_H__
#define __LIBOBJECT_NET_SSH_CHANNEL_H__

#include <libobject/basic_types.h>
#include <libobject/net/ssh/ssh_transport.h>

/*
 * SSH 通道（RFC 4254），首版只实现 session + exec：
 *   CHANNEL_OPEN(session) -> OPEN_CONFIRMATION
 *   CHANNEL_REQUEST(exec) -> SUCCESS/FAILURE
 *   CHANNEL_DATA / EXTENDED_DATA / EOF / exit-status / CLOSE
 *
 * 回调返回 1 表示继续；返回负值会中止会话。
 */

#define SSH_CHANNEL_WINDOW_SIZE  (1024 * 1024)
#define SSH_CHANNEL_MAX_PACKET    32768

#define SSH_MSG_CHANNEL_OPEN               90
#define SSH_MSG_CHANNEL_OPEN_CONFIRMATION  91
#define SSH_MSG_CHANNEL_OPEN_FAILURE       92
#define SSH_MSG_CHANNEL_WINDOW_ADJUST      93
#define SSH_MSG_CHANNEL_DATA               94
#define SSH_MSG_CHANNEL_EXTENDED_DATA      95
#define SSH_MSG_CHANNEL_EOF                96
#define SSH_MSG_CHANNEL_CLOSE              97
#define SSH_MSG_CHANNEL_REQUEST            98
#define SSH_MSG_CHANNEL_SUCCESS            99
#define SSH_MSG_CHANNEL_FAILURE           100

typedef struct ssh_channel_s {
    ssh_transport_t *transport;

    uint32_t local_id;
    uint32_t remote_id;
    uint32_t local_window;
    uint32_t remote_window;             /* 对端允许我发送的窗口 */
    uint32_t remote_max_packet;

    int opened;
    int eof;
    int closed;

    int got_exit_status;
    int exit_status;

    int (*on_stdout)(void *ctx, const uint8_t *data, int len);
    int (*on_stderr)(void *ctx, const uint8_t *data, int len);
    void *ctx;
} ssh_channel_t;

int ssh_channel_open_session(ssh_channel_t *ch, ssh_transport_t *t);

int ssh_channel_exec(ssh_channel_t *ch, const char *command);

/* 处理报文直到 CHANNEL_CLOSE；成功返回 1 */
int ssh_channel_run(ssh_channel_t *ch);

int ssh_channel_send_data(ssh_channel_t *ch, const uint8_t *data, int len);

void ssh_channel_close(ssh_channel_t *ch);

#endif

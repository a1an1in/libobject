/**
 * @file channel.c
 * @Synopsis  SSH 通道（RFC 4254）：session + exec、接收 stdout/stderr/exit-status
 */
#include <stdlib.h>
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_channel.h>
#include <libobject/net/ssh/ssh_wire.h>

#define SSH_MSG_EXT_INFO 7
#define SSH_MSG_GLOBAL_REQUEST  80
#define SSH_MSG_REQUEST_SUCCESS 81
#define SSH_MSG_REQUEST_FAILURE 82

static uint32_t __get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int __read_u32(const uint8_t *in, int in_len, int *off, uint32_t *v)
{
    if (*off + 4 > in_len) {
        return -1;
    }
    *v = __get_u32(in + *off);
    *off += 4;

    return 1;
}

static int __read_string(const uint8_t *in, int in_len, int *off,
                         const uint8_t **s, int *s_len)
{
    uint32_t len;

    if (*off + 4 > in_len) {
        return -1;
    }
    len = __get_u32(in + *off);
    *off += 4;
    if ((uint32_t)(in_len - *off) < len) {
        return -1;
    }
    *s = in + *off;
    *s_len = (int)len;
    *off += (int)len;

    return 1;
}

static int __skip_transport_msg(uint8_t msg_type)
{
    return msg_type == SSH_MSG_IGNORE || msg_type == SSH_MSG_DEBUG ||
           msg_type == SSH_MSG_EXT_INFO;
}

/* OpenSSH 认证成功后会发 hostkeys-00@openssh.com；不支持就回 REQUEST_FAILURE */
static int __handle_global_request(ssh_transport_t *t,
                                   const uint8_t *body, int body_len)
{
    int off = 0;
    const uint8_t *name = NULL;
    int name_len = 0;
    int want_reply;
    int ret = 0;

    TRY {
        EXEC(__read_string(body, body_len, &off, &name, &name_len));
        THROW_IF(off + 1 > body_len, -1);
        want_reply = body[off];

        dbg_str(DBG_DETAIL, "ssh channel: global request '%.*s'",
                name_len, (const char *)name);

        if (want_reply) {
            EXEC(ssh_transport_send_packet(t, SSH_MSG_REQUEST_FAILURE,
                                           NULL, 0));
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh channel: handle global request failed");
    }

    return ret;
}

static int __handle_window_adjust(ssh_channel_t *ch,
                                  const uint8_t *body, int body_len)
{
    int off = 0;
    uint32_t recipient = 0, add = 0;
    int ret = 0;

    TRY {
        EXEC(__read_u32(body, body_len, &off, &recipient));
        EXEC(__read_u32(body, body_len, &off, &add));
        if (recipient == ch->local_id) {
            ch->remote_window += add;
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh channel: window adjust parse failed");
    }

    return ret;
}

static int __send_window_adjust(ssh_channel_t *ch, uint32_t bytes)
{
    uint8_t body[8];
    int off = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_wire_put_u32(body, sizeof(body), &off, ch->remote_id));
        EXEC(ssh_wire_put_u32(body, sizeof(body), &off, bytes));
        EXEC(ssh_transport_send_packet(ch->transport,
                                       SSH_MSG_CHANNEL_WINDOW_ADJUST,
                                       body, off));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh channel: window adjust failed");
    }

    return ret;
}

int ssh_channel_open_session(ssh_channel_t *ch, ssh_transport_t *t)
{
    uint8_t body[256], reply[1024];
    uint8_t msg_type = 0;
    int body_len = 0, reply_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(ch == NULL || t == NULL, -1);

        memset(ch, 0, sizeof(*ch));
        ch->transport = t;
        ch->local_id = 0;
        ch->local_window = SSH_CHANNEL_WINDOW_SIZE;
        ch->remote_window = 0;

        body_len = 0;
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len, "session"));
        EXEC(ssh_wire_put_u32(body, sizeof(body), &body_len, ch->local_id));
        EXEC(ssh_wire_put_u32(body, sizeof(body), &body_len, ch->local_window));
        EXEC(ssh_wire_put_u32(body, sizeof(body), &body_len,
                              SSH_CHANNEL_MAX_PACKET));
        EXEC(ssh_transport_send_packet(t, SSH_MSG_CHANNEL_OPEN,
                                       body, body_len));

        for (;;) {
            EXEC(ssh_transport_recv_packet(t, &msg_type, reply,
                                           sizeof(reply), &reply_len));
            if (__skip_transport_msg(msg_type)) {
                continue;
            }
            if (msg_type == SSH_MSG_GLOBAL_REQUEST) {
                EXEC(__handle_global_request(t, reply, reply_len));
                continue;
            }
            break;
        }

        if (msg_type == SSH_MSG_CHANNEL_OPEN_FAILURE) {
            int off = 0;
            uint32_t recipient = 0, reason = 0;
            const uint8_t *desc = NULL;
            int desc_len = 0;

            EXEC(__read_u32(reply, reply_len, &off, &recipient));
            EXEC(__read_u32(reply, reply_len, &off, &reason));
            EXEC(__read_string(reply, reply_len, &off, &desc, &desc_len));
            dbg_str(DBG_ERROR, "ssh channel: open failed, reason=%u, desc='%.*s'",
                    reason, desc_len, desc == NULL ? "" : (const char *)desc);
            THROW(-1);
        }

        THROW_IF(msg_type != SSH_MSG_CHANNEL_OPEN_CONFIRMATION, -1);
        {
            int off = 0;
            uint32_t recipient = 0;

            EXEC(__read_u32(reply, reply_len, &off, &recipient));
            THROW_IF(recipient != ch->local_id, -1);
            EXEC(__read_u32(reply, reply_len, &off, &ch->remote_id));
            EXEC(__read_u32(reply, reply_len, &off, &ch->remote_window));
            EXEC(__read_u32(reply, reply_len, &off, &ch->remote_max_packet));
        }

        ch->opened = 1;
        dbg_str(DBG_DETAIL, "ssh channel: open ok, remote id=%u, window=%u",
                ch->remote_id, ch->remote_window);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh channel: open session failed");
    }

    return ret;
}

int ssh_channel_exec(ssh_channel_t *ch, const char *command)
{
    uint8_t body[1024], reply[256];
    uint8_t msg_type = 0;
    int body_len = 0, reply_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(ch == NULL || !ch->opened || command == NULL, -1);

        body_len = 0;
        EXEC(ssh_wire_put_u32(body, sizeof(body), &body_len, ch->remote_id));
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len, "exec"));
        THROW_IF(body_len + 1 > (int)sizeof(body), -1);
        body[body_len++] = 1;              /* want_reply */
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len, command));
        EXEC(ssh_transport_send_packet(ch->transport,
                                       SSH_MSG_CHANNEL_REQUEST,
                                       body, body_len));

        for (;;) {
            EXEC(ssh_transport_recv_packet(ch->transport, &msg_type, reply,
                                           sizeof(reply), &reply_len));
            if (__skip_transport_msg(msg_type)) {
                continue;
            }
            if (msg_type == SSH_MSG_GLOBAL_REQUEST) {
                EXEC(__handle_global_request(ch->transport, reply, reply_len));
                continue;
            }
            if (msg_type == SSH_MSG_CHANNEL_WINDOW_ADJUST) {
                EXEC(__handle_window_adjust(ch, reply, reply_len));
                continue;
            }
            break;
        }

        if (msg_type != SSH_MSG_CHANNEL_SUCCESS) {
            dbg_str(DBG_ERROR, "ssh channel: exec reply type=%d, len=%d",
                    msg_type, reply_len);
            dbg_buf(DBG_ERROR, "exec-reply:", reply, reply_len);
            THROW(-1);
        }
        {
            int off = 0;
            uint32_t recipient = 0;

            THROW_IF(reply_len < 4, -1);
            EXEC(__read_u32(reply, reply_len, &off, &recipient));
            THROW_IF(recipient != ch->local_id, -1);
        }
        dbg_str(DBG_DETAIL, "ssh channel: exec accepted");
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh channel: exec failed");
    }

    return ret;
}

int ssh_channel_send_data(ssh_channel_t *ch, const uint8_t *data, int len)
{
    int off = 0;
    int ret = 0;

    TRY {
        THROW_IF(ch == NULL || !ch->opened, -1);
        THROW_IF(data == NULL && len > 0, -1);

        while (off < len) {
            int chunk = len - off;
            uint8_t body[SSH_CHANNEL_MAX_PACKET + 64];
            int body_len = 0;

            if (chunk > (int)ch->remote_max_packet) {
                chunk = (int)ch->remote_max_packet;
            }
            THROW_IF(chunk > (int)ch->remote_window, -1);

            EXEC(ssh_wire_put_u32(body, sizeof(body), &body_len,
                                  ch->remote_id));
            EXEC(ssh_wire_put_string(body, sizeof(body), &body_len,
                                     data + off, chunk));
            EXEC(ssh_transport_send_packet(ch->transport,
                                           SSH_MSG_CHANNEL_DATA,
                                           body, body_len));
            ch->remote_window -= (uint32_t)chunk;
            off += chunk;
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh channel: send data failed");
    }

    return ret;
}

static int __handle_request(ssh_channel_t *ch, const uint8_t *body, int body_len)
{
    int off = 0;
    uint32_t recipient = 0;
    const uint8_t *req = NULL;
    int req_len = 0;
    int ret = 0;

    TRY {
        EXEC(__read_u32(body, body_len, &off, &recipient));
        THROW_IF(recipient != ch->local_id, -1);
        EXEC(__read_string(body, body_len, &off, &req, &req_len));
        THROW_IF(off + 1 > body_len, -1);
        off++;                             /* want_reply */

        if (req_len == strlen("exit-status") &&
            memcmp(req, "exit-status", (size_t)req_len) == 0) {
            uint32_t status = 0;

            EXEC(__read_u32(body, body_len, &off, &status));
            ch->exit_status = (int)status;
            ch->got_exit_status = 1;
            dbg_str(DBG_DETAIL, "ssh channel: exit-status %u", status);
        } else {
            dbg_str(DBG_DETAIL, "ssh channel: ignore request '%.*s'",
                    req_len, (const char *)req);
        }
    } CATCH (ret) {
    }

    return ret;
}

int ssh_channel_run(ssh_channel_t *ch)
{
    uint8_t *body = NULL;
    uint8_t msg_type = 0;
    int body_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(ch == NULL || !ch->opened, -1);

        body = malloc(SSH_CHANNEL_MAX_PACKET + 256);
        THROW_IF(body == NULL, -1);

        while (!ch->closed) {
            EXEC(ssh_transport_recv_packet(ch->transport, &msg_type, body,
                                           SSH_CHANNEL_MAX_PACKET + 256,
                                           &body_len));

            switch (msg_type) {
            case SSH_MSG_CHANNEL_WINDOW_ADJUST:
                EXEC(__handle_window_adjust(ch, body, body_len));
                break;
            case SSH_MSG_CHANNEL_DATA: {
                int off = 0;
                uint32_t recipient = 0;
                const uint8_t *data = NULL;
                int data_len = 0;

                EXEC(__read_u32(body, body_len, &off, &recipient));
                EXEC(__read_string(body, body_len, &off, &data, &data_len));
                if (recipient == ch->local_id && data_len > 0) {
                    if (ch->on_stdout != NULL &&
                        ch->on_stdout(ch->ctx, data, data_len) < 0) {
                        THROW(-1);
                    }
                    EXEC(__send_window_adjust(ch, (uint32_t)data_len));
                }
                break;
            }
            case SSH_MSG_CHANNEL_EXTENDED_DATA: {
                int off = 0;
                uint32_t recipient = 0, data_type = 0;
                const uint8_t *data = NULL;
                int data_len = 0;

                EXEC(__read_u32(body, body_len, &off, &recipient));
                EXEC(__read_u32(body, body_len, &off, &data_type));
                EXEC(__read_string(body, body_len, &off, &data, &data_len));
                if (recipient == ch->local_id && data_len > 0) {
                    if (ch->on_stderr != NULL &&
                        ch->on_stderr(ch->ctx, data, data_len) < 0) {
                        THROW(-1);
                    }
                    EXEC(__send_window_adjust(ch, (uint32_t)data_len));
                }
                break;
            }
            case SSH_MSG_CHANNEL_EOF: {
                ch->eof = 1;
                break;
            }
            case SSH_MSG_CHANNEL_CLOSE: {
                ch->closed = 1;
                /* 回 CLOSE（如果还没发过） */
                {
                    uint8_t close_body[4];
                    int off = 0;

                    EXEC(ssh_wire_put_u32(close_body, sizeof(close_body),
                                          &off, ch->remote_id));
                    EXEC(ssh_transport_send_packet(ch->transport,
                                                   SSH_MSG_CHANNEL_CLOSE,
                                                   close_body, off));
                }
                break;
            }
            case SSH_MSG_CHANNEL_REQUEST:
                EXEC(__handle_request(ch, body, body_len));
                break;
            case SSH_MSG_CHANNEL_SUCCESS:
            case SSH_MSG_CHANNEL_FAILURE:
            case SSH_MSG_REQUEST_SUCCESS:
            case SSH_MSG_REQUEST_FAILURE:
                break;
            case SSH_MSG_GLOBAL_REQUEST:
                EXEC(__handle_global_request(ch->transport, body, body_len));
                break;
            default:
                if (!__skip_transport_msg(msg_type)) {
                    dbg_str(DBG_DETAIL, "ssh channel: skip msg type %d",
                            msg_type);
                }
                break;
            }
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh channel: run failed");
    }

    free(body);

    return ret;
}

void ssh_channel_close(ssh_channel_t *ch)
{
    uint8_t body[4];
    int off = 0;

    if (ch == NULL || !ch->opened || ch->closed) {
        return;
    }

    if (ssh_wire_put_u32(body, sizeof(body), &off, ch->remote_id) > 0) {
        if (ssh_transport_send_packet(ch->transport, SSH_MSG_CHANNEL_CLOSE,
                                      body, off) < 0) {
            dbg_str(DBG_ERROR, "ssh channel: close failed");
        }
    }
    ch->closed = 1;
}

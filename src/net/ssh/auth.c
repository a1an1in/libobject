/**
 * @file auth.c
 * @Synopsis  SSH 用户认证（RFC 4252）：service request / none / password
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_auth.h>
#include <libobject/net/ssh/ssh_wire.h>

#define SSH_MSG_EXT_INFO 7

static uint32_t __get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

/* 等待认证结果；成功返回 1，*success 表示是否 SUCCESS，方法列表写入 methods */
static int __wait_auth_reply(ssh_transport_t *t,
                             char *methods, int methods_cap,
                             int *success)
{
    uint8_t body[1024];
    uint8_t msg_type = 0;
    int body_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || success == NULL, -1);

        for (;;) {
            EXEC(ssh_transport_recv_packet(t, &msg_type, body,
                                           sizeof(body), &body_len));

            if (msg_type == SSH_MSG_USERAUTH_SUCCESS) {
                *success = 1;
                break;
            }

            if (msg_type == SSH_MSG_USERAUTH_FAILURE) {
                uint32_t list_len;

                THROW_IF(body_len < 5, -1);
                list_len = __get_u32(body);
                THROW_IF((uint32_t)(body_len - 5) < list_len, -1);
                THROW_IF((int)list_len + 1 > methods_cap, -1);

                if (methods != NULL) {
                    memcpy(methods, body + 4, list_len);
                    methods[list_len] = '\0';
                }
                *success = 0;
                break;
            }

            /* IGNORE / DEBUG / EXT_INFO / BANNER：跳过继续等待 */
            if (msg_type == SSH_MSG_IGNORE || msg_type == SSH_MSG_DEBUG ||
                msg_type == SSH_MSG_EXT_INFO ||
                msg_type == SSH_MSG_USERAUTH_BANNER) {
                continue;
            }

            dbg_str(DBG_ERROR, "ssh auth: unexpected msg type %d", msg_type);
            THROW(-1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh auth: wait reply failed");
    }

    return ret;
}

int ssh_auth_request_service(ssh_transport_t *t)
{
    uint8_t body[128];
    uint8_t reply[128];
    uint8_t msg_type = 0;
    int body_len = 0, reply_len = 0;
    uint32_t list_len;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL, -1);

        body_len = 0;
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len,
                                  "ssh-userauth"));
        EXEC(ssh_transport_send_packet(t, SSH_MSG_SERVICE_REQUEST,
                                       body, body_len));

        for (;;) {
            EXEC(ssh_transport_recv_packet(t, &msg_type, reply,
                                           sizeof(reply), &reply_len));

            if (msg_type == SSH_MSG_IGNORE || msg_type == SSH_MSG_DEBUG ||
                msg_type == SSH_MSG_EXT_INFO ||
                msg_type == SSH_MSG_USERAUTH_BANNER) {
                continue;
            }
            break;
        }

        THROW_IF(msg_type != SSH_MSG_SERVICE_ACCEPT, -1);
        THROW_IF(reply_len < 4, -1);
        list_len = __get_u32(reply);
        THROW_IF((int)list_len != reply_len - 4, -1);
        THROW_IF(list_len != strlen("ssh-userauth"), -1);
        THROW_IF(memcmp(reply + 4, "ssh-userauth", list_len) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh auth: service request failed");
    }

    return ret;
}

static int __send_userauth(ssh_transport_t *t, const char *user,
                           const char *method,
                           const char *password /* NULL for none */)
{
    uint8_t body[1024];
    int body_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || user == NULL || method == NULL, -1);
        THROW_IF(password == NULL && !strcmp(method, "password"), -1);

        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len, user));
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len,
                                  "ssh-connection"));
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len, method));

        if (!strcmp(method, "password")) {
            THROW_IF(body_len + 1 > (int)sizeof(body), -1);
            body[body_len++] = 0;              /* boolean: FALSE, 非改密 */
            EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len, password));
        }

        EXEC(ssh_transport_send_packet(t, SSH_MSG_USERAUTH_REQUEST,
                                       body, body_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh auth: send userauth failed");
    }

    return ret;
}

int ssh_auth_none(ssh_transport_t *t, const char *user,
                  char *methods, int methods_cap)
{
    int success = 0;
    int ret = 0;

    TRY {
        THROW_IF(methods == NULL || methods_cap <= 0, -1);

        EXEC(__send_userauth(t, user, "none", NULL));
        EXEC(__wait_auth_reply(t, methods, methods_cap, &success));

        dbg_str(DBG_DETAIL, "ssh auth none: success=%d, methods='%s'",
                success, methods);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh auth: none probe failed");
    }

    return ret;
}

int ssh_auth_password(ssh_transport_t *t, const char *user,
                      const char *password)
{
    char methods[256] = {0};
    int success = 0;
    int ret = 0;

    TRY {
        EXEC(__send_userauth(t, user, "password", password));
        EXEC(__wait_auth_reply(t, methods, sizeof(methods), &success));

        if (!success) {
            dbg_str(DBG_ERROR, "ssh auth: password rejected, methods='%s'",
                    methods);
            THROW(-1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh auth: password failed");
    }

    return ret;
}

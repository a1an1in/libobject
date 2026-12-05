/**
 * @file auth.c
 * @Synopsis  SSH 用户认证（RFC 4252）：service request / none / password
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_auth.h>
#include <libobject/net/ssh/ssh_wire.h>
#include <libobject/crypto/Sign.h>

#define SSH_MSG_EXT_INFO 7

/* 等待认证结果；成功返回 1，*success 表示是否 SUCCESS，方法列表写入 methods */
static int ssh_auth_wait_reply(ssh_transport_t *t,
                             char *methods, int methods_cap,
                             int *success)
{
    uint8_t body[1024];
    uint8_t msg_type = 0;
    int body_len = 0;
    uint32_t list_len = 0;
    int list_off = 0;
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
                THROW_IF(body_len < 5, -1);
                EXEC(ssh_wire_get_u32(body, body_len, &list_off, &list_len));
                THROW_IF((uint32_t)(body_len - 5) < list_len, -1);
                THROW_IF((int)list_len + 1 > methods_cap, -1);

                if (methods != NULL) {
                    memcpy(methods, body + list_off, list_len);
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
    int list_off = 0;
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
        {
            EXEC(ssh_wire_get_u32(reply, reply_len, &list_off, &list_len));
            THROW_IF((int)list_len != reply_len - list_off, -1);
            THROW_IF(list_len != strlen("ssh-userauth"), -1);
            THROW_IF(memcmp(reply + list_off, "ssh-userauth", list_len) != 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh auth: service request failed");
    }

    return ret;
}

static int ssh_auth_send_userauth(ssh_transport_t *t, const char *user,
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

        EXEC(ssh_auth_send_userauth(t, user, "none", NULL));
        EXEC(ssh_auth_wait_reply(t, methods, methods_cap, &success));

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
        EXEC(ssh_auth_send_userauth(t, user, "password", password));
        EXEC(ssh_auth_wait_reply(t, methods, sizeof(methods), &success));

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

int ssh_auth_publickey(ssh_transport_t *t, const char *user,
                       const ssh_private_key_t *key)
{
    allocator_t *allocator = allocator_get_default_instance();
    uint8_t data[2048], body[4096], sig_blob[256];
    uint8_t sig[64];
    char methods[256] = {0};
    int data_len = 0, body_len = 0, sig_blob_len = 0;
    int sig_len = (int)sizeof(sig);
    int success = 0;
    sign_key_t sign_key;
    Sign *sign = NULL;
    uint32_t sid_len = 0;
    uint8_t *p = NULL;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || user == NULL || key == NULL, -1);
        THROW_IF(key->priv_len != 64 || key->pub_len != 32, -1);
        THROW_IF(strcmp(key->type, "ssh-ed25519") != 0, -1);

        /* 待签名数据：string session_id || byte 50 || 请求字段 */
        {
            sid_len = sizeof(t->session_id);
            p = data;

            p[0] = (uint8_t)(sid_len >> 24);
            p[1] = (uint8_t)(sid_len >> 16);
            p[2] = (uint8_t)(sid_len >> 8);
            p[3] = (uint8_t)sid_len;
            memcpy(p + 4, t->session_id, sid_len);
            data_len = 4 + (int)sid_len;

            data[data_len++] = SSH_MSG_USERAUTH_REQUEST;
            EXEC(ssh_wire_put_cstring(data, sizeof(data), &data_len, user));
            EXEC(ssh_wire_put_cstring(data, sizeof(data), &data_len,
                                      "ssh-connection"));
            EXEC(ssh_wire_put_cstring(data, sizeof(data), &data_len,
                                      "publickey"));
            THROW_IF(data_len + 1 > (int)sizeof(data), -1);
            data[data_len++] = 1;          /* TRUE：带签名 */
            EXEC(ssh_wire_put_cstring(data, sizeof(data), &data_len,
                                      "ssh-ed25519"));
            EXEC(ssh_wire_put_string(data, sizeof(data), &data_len,
                                     key->pub_blob, key->pub_blob_len));
        }

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, "ed25519"));

        memset(&sign_key, 0, sizeof(sign_key));
        sign_key.type = SIGN_KEY_ED25519_PRIVATE;
        sign_key.priv = key->priv;
        sign_key.priv_len = key->priv_len;

        EXEC(sign->sign(sign, &sign_key, data, data_len, sig, &sig_len));
        THROW_IF(sig_len != 64, -1);

        sig_blob_len = 0;
        EXEC(ssh_wire_put_cstring(sig_blob, sizeof(sig_blob), &sig_blob_len,
                                  "ssh-ed25519"));
        EXEC(ssh_wire_put_string(sig_blob, sizeof(sig_blob), &sig_blob_len,
                                 sig, sig_len));

        body_len = 0;
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len, user));
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len,
                                  "ssh-connection"));
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len,
                                  "publickey"));
        THROW_IF(body_len + 1 > (int)sizeof(body), -1);
        body[body_len++] = 1;              /* has signature */
        EXEC(ssh_wire_put_cstring(body, sizeof(body), &body_len,
                                  "ssh-ed25519"));
        EXEC(ssh_wire_put_string(body, sizeof(body), &body_len,
                                 key->pub_blob, key->pub_blob_len));
        EXEC(ssh_wire_put_string(body, sizeof(body), &body_len,
                                 sig_blob, sig_blob_len));

        EXEC(ssh_transport_send_packet(t, SSH_MSG_USERAUTH_REQUEST,
                                       body, body_len));
        EXEC(ssh_auth_wait_reply(t, methods, sizeof(methods), &success));

        if (!success) {
            dbg_str(DBG_ERROR, "ssh auth: publickey rejected, methods='%s'",
                    methods);
            THROW(-1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh auth: publickey failed");
    } FINALLY {
        object_destroy(sign);
    }

    return ret;
}

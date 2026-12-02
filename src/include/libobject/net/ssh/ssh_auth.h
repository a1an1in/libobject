#ifndef __LIBOBJECT_NET_SSH_AUTH_H__
#define __LIBOBJECT_NET_SSH_AUTH_H__

#include <libobject/basic_types.h>
#include <libobject/net/ssh/ssh_transport.h>
#include <libobject/net/ssh/ssh_keyfile.h>

/*
 * SSH 用户认证（RFC 4252），当前实现：
 *   - service request：ssh-userauth
 *   - none：探测可接受的方法
 *   - password：明文口令（走加密传输层）
 *
 * 所有函数成功返回 1，失败返回负值。
 */

#define SSH_MSG_USERAUTH_REQUEST 50
#define SSH_MSG_USERAUTH_FAILURE 51
#define SSH_MSG_USERAUTH_SUCCESS 52
#define SSH_MSG_USERAUTH_BANNER  53

/* 请求 "ssh-userauth" 服务并等待 SERVICE_ACCEPT */
int ssh_auth_request_service(ssh_transport_t *t);

/* 发送 method=none，读取 FAILURE 的方法列表（不含结尾 '\0'） */
int ssh_auth_none(ssh_transport_t *t, const char *user,
                  char *methods, int methods_cap);

/* 发送 method=password；成功返回 1，认证失败/协议错误返回负值 */
int ssh_auth_password(ssh_transport_t *t, const char *user,
                      const char *password);

/* Ed25519 公钥认证（私钥来自未加密 OpenSSH 私钥文件） */
int ssh_auth_publickey(ssh_transport_t *t, const char *user,
                       const ssh_private_key_t *key);

#endif

#ifndef __LIBOBJECT_NET_SSH_KEX_SESSION_H__
#define __LIBOBJECT_NET_SSH_KEX_SESSION_H__

#include <libobject/net/ssh/ssh_transport.h>

/*
 * 客户端 KEX 会话（curve25519-sha256）：
 *   发送/接收 KEXINIT -> 协商 -> ECDH_INIT/REPLY -> 验签 H
 *   -> 派生 A~F -> 收发 NEWKEYS
 *
 * 调用前需先完成 ssh_transport_exchange_banner()。
 * 成功返回 1，并把会话密钥写入 transport。
 */
int ssh_kex_session_run(ssh_transport_t *t);

#endif

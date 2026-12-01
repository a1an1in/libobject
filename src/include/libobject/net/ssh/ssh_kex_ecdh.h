#ifndef __LIBOBJECT_NET_SSH_KEX_ECDH_H__
#define __LIBOBJECT_NET_SSH_KEX_ECDH_H__

#include <libobject/basic_types.h>

/*
 * curve25519-sha256 的 KEX 报文 payload（RFC 8731 + RFC 4253 §8）：
 *   SSH_MSG_KEX_ECDH_INIT : string Q_C
 *   SSH_MSG_KEX_ECDH_REPLY: string K_S, string Q_S, string Signature
 * 这里只处理 payload 本体（不含消息类型字节）。
 */

int ssh_kex_ecdh_init_encode(uint8_t *out, int cap, int *out_len,
                             const uint8_t q_c[32]);
int ssh_kex_ecdh_init_decode(const uint8_t *in, int in_len, uint8_t q_c[32]);

int ssh_kex_ecdh_reply_encode(uint8_t *out, int cap, int *out_len,
                              const uint8_t *k_s, int k_s_len,
                              const uint8_t q_s[32],
                              const uint8_t *sig, int sig_len);

int ssh_kex_ecdh_reply_decode(const uint8_t *in, int in_len,
                              uint8_t *k_s, int k_s_cap, int *k_s_len,
                              uint8_t q_s[32],
                              uint8_t *sig, int sig_cap, int *sig_len);

#endif

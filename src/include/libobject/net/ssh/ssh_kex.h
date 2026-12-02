#ifndef __LIBOBJECT_NET_SSH_KEX_H__
#define __LIBOBJECT_NET_SSH_KEX_H__

#include <libobject/basic_types.h>

/*
 * SSH KEX 报文层（RFC 4253 §7.1、RFC 8731）：
 *   - KEXINIT payload 编解码
 *   - KEXINIT 算法协商
 *   - curve25519-sha256 的 KEX_ECDH_INIT/REPLY payload 编解码
 *
 * 每个 name-list 上限 SSH_KEXINIT_NAME_MAX 字节（含结尾 0）。
 * 编解码只处理 payload 本体（不含消息类型字节），
 * 调用方用 packet 层封装。
 */

#define SSH_KEXINIT_NAME_MAX 1024
#define SSH_KEXINIT_LANG_MAX 256

typedef struct ssh_kexinit_s {
    uint8_t cookie[16];

    char kex[SSH_KEXINIT_NAME_MAX];
    char hostkey[SSH_KEXINIT_NAME_MAX];
    char enc_c2s[SSH_KEXINIT_NAME_MAX];
    char enc_s2c[SSH_KEXINIT_NAME_MAX];
    char mac_c2s[SSH_KEXINIT_NAME_MAX];
    char mac_s2c[SSH_KEXINIT_NAME_MAX];
    char comp_c2s[SSH_KEXINIT_NAME_MAX];
    char comp_s2c[SSH_KEXINIT_NAME_MAX];
    char lang_c2s[SSH_KEXINIT_LANG_MAX];
    char lang_s2c[SSH_KEXINIT_LANG_MAX];

    uint8_t first_kex_packet_follows;
    uint32_t reserved;
} ssh_kexinit_t;

/* 编码 payload 本体；成功返回 1，*out_len 为写入长度 */
int ssh_kexinit_encode(uint8_t *out, int out_cap, int *out_len,
                       const ssh_kexinit_t *init);

/* 解码 payload 本体（不含消息类型）；成功返回 1，数据不完整返回 -1 */
int ssh_kexinit_decode(const uint8_t *in, int in_len, ssh_kexinit_t *init);

/* 协商结果（按客户端偏好顺序选出的算法名） */
typedef struct ssh_kex_negotiated_s {
    char kex[SSH_KEXINIT_NAME_MAX];
    char hostkey[SSH_KEXINIT_NAME_MAX];
    char enc_c2s[SSH_KEXINIT_NAME_MAX];
    char enc_s2c[SSH_KEXINIT_NAME_MAX];
    char mac_c2s[SSH_KEXINIT_NAME_MAX];
    char mac_s2c[SSH_KEXINIT_NAME_MAX];
    char comp_c2s[SSH_KEXINIT_NAME_MAX];
    char comp_s2c[SSH_KEXINIT_NAME_MAX];
} ssh_kex_negotiated_t;

/* 按客户端列表顺序协商；成功返回 1，无交集返回负值 */
int ssh_kex_negotiate(const ssh_kexinit_t *client, const ssh_kexinit_t *server,
                      ssh_kex_negotiated_t *out);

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

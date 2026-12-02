#ifndef __LIBOBJECT_NET_SSH_TRANSPORT_H__
#define __LIBOBJECT_NET_SSH_TRANSPORT_H__

#include <libobject/basic_types.h>
#include <libobject/net/ssh/ssh_kex.h>

/*
 * SSH 传输层（RFC 4253）基础部分：
 *   - banner 交换（版本串）
 *   - 明文报文收发（加密管线在后续阶段接入）
 *   - 会话密钥结构（由 kex_session.c 填充）
 *
 * I/O 回调语义：返回本次处理的字节数（>0），失败返回负值。
 * send/recv 内部会循环直到写/读完请求长度。
 */

#define SSH_TRANSPORT_VERSION_MAX   256
#define SSH_TRANSPORT_SOFTWARE_MAX   64
#define SSH_TRANSPORT_KEX_BLOB_MAX 4096
#define SSH_TRANSPORT_HOSTKEY_MAX  1024
#define SSH_TRANSPORT_ALG_MAX        64
#define SSH_TRANSPORT_KEY_MAX        32
#define SSH_TRANSPORT_IV_MAX         16
#define SSH_TRANSPORT_MAC_MAX        32

#define SSH_TRANSPORT_CLIENT 0
#define SSH_TRANSPORT_SERVER 1

/* RFC 4250 message numbers（首版用到） */
#define SSH_MSG_DISCONNECT           1
#define SSH_MSG_IGNORE               2
#define SSH_MSG_UNIMPLEMENTED        3
#define SSH_MSG_DEBUG                4
#define SSH_MSG_SERVICE_REQUEST      5
#define SSH_MSG_SERVICE_ACCEPT       6
#define SSH_MSG_KEXINIT             20
#define SSH_MSG_NEWKEYS             21
#define SSH_MSG_KEX_ECDH_INIT       30
#define SSH_MSG_KEX_ECDH_REPLY      31

typedef int (*ssh_transport_write_fn)(void *ctx, const uint8_t *buf, int len);
typedef int (*ssh_transport_read_fn)(void *ctx, uint8_t *buf, int len);

/* 可选的主机密钥信任检查（known_hosts）。协议层验签始终会做。 */
typedef int (*ssh_transport_hostkey_fn)(void *ctx, const char *alg,
                                        const uint8_t *blob, int blob_len,
                                        const uint8_t *h, int h_len);

typedef struct ssh_transport_s {
    /* I/O */
    ssh_transport_write_fn write;
    ssh_transport_read_fn  read;
    ssh_transport_hostkey_fn hostkey_check;
    void *io_ctx;

    char software[SSH_TRANSPORT_SOFTWARE_MAX];
    char v_c[SSH_TRANSPORT_VERSION_MAX];   /* 不含 CRLF */
    char v_s[SSH_TRANSPORT_VERSION_MAX];   /* 不含 CRLF */

    /* KEXINIT 与协商结果 */
    ssh_kexinit_t client_kexinit;
    ssh_kexinit_t server_kexinit;
    ssh_kex_negotiated_t negotiated;

    /* I_C / I_S：payload 本体（含 SSH_MSG_KEXINIT 消息类型字节） */
    uint8_t i_c[SSH_TRANSPORT_KEX_BLOB_MAX];
    int i_c_len;
    uint8_t i_s[SSH_TRANSPORT_KEX_BLOB_MAX];
    int i_s_len;

    /* 主机密钥 blob 与算法 */
    uint8_t k_s[SSH_TRANSPORT_HOSTKEY_MAX];
    int k_s_len;
    char hostkey_alg[SSH_TRANSPORT_ALG_MAX];

    uint8_t h[32];                         /* exchange hash */
    uint8_t session_id[32];

    /* 协商出的加密参数 */
    int block_size_c2s, block_size_s2c;
    int key_len_c2s, key_len_s2c;
    int mac_len_c2s, mac_len_s2c;

    /* RFC 4253 §7.2 派生结果 */
    uint8_t iv_c2s[SSH_TRANSPORT_IV_MAX];
    int iv_c2s_len;
    uint8_t iv_s2c[SSH_TRANSPORT_IV_MAX];
    int iv_s2c_len;
    uint8_t key_c2s[SSH_TRANSPORT_KEY_MAX];
    int key_c2s_len;
    uint8_t key_s2c[SSH_TRANSPORT_KEY_MAX];
    int key_s2c_len;
    uint8_t mac_c2s[SSH_TRANSPORT_MAC_MAX];
    int mac_c2s_len;
    uint8_t mac_s2c[SSH_TRANSPORT_MAC_MAX];
    int mac_s2c_len;

    uint32_t seq_out;
    uint32_t seq_in;
    int keys_ready;
    int role;                              /* SSH_TRANSPORT_CLIENT / SERVER */

    /* 加密管线对象（Skcipher Ctr(Aes)），由 activate_keys 创建 */
    void *cipher_out;
    void *cipher_in;
} ssh_transport_t;

int ssh_transport_init(ssh_transport_t *t,
                       ssh_transport_write_fn write,
                       ssh_transport_read_fn read,
                       void *io_ctx,
                       const char *software,
                       ssh_transport_hostkey_fn hostkey_check);

/* 发送客户端 banner，读取服务端 banner（跳过前置注释行） */
int ssh_transport_exchange_banner(ssh_transport_t *t);

/* 明文报文收发（payload = msg_type + body） */
int ssh_transport_send_packet(ssh_transport_t *t, uint8_t msg_type,
                              const uint8_t *body, int body_len);
int ssh_transport_recv_packet(ssh_transport_t *t, uint8_t *msg_type,
                              uint8_t *body, int body_cap, int *body_len);

/* 按 role + 派生密钥创建 AES-CTR 收发对象（可在 rekey 后重复调用） */
int ssh_transport_activate_keys(ssh_transport_t *t);

/* 释放加密对象（不关闭 I/O） */
void ssh_transport_deinit(ssh_transport_t *t);

#endif

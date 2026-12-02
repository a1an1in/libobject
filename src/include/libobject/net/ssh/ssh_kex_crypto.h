#ifndef __LIBOBJECT_NET_SSH_KEX_CRYPTO_H__
#define __LIBOBJECT_NET_SSH_KEX_CRYPTO_H__

#include <libobject/basic_types.h>

/*
 * SSH 密钥交换的密码学辅助（curve25519-sha256）。
 *  - exchange hash H（RFC 4253 §8）
 *  - 会话密钥派生（RFC 4253 §7.2）
 *  - curve25519 临时密钥对与共享密钥（mpint 编码）
 */

/* H = SHA256(V_C || V_S || I_C || I_S || K_S || Q_C || Q_S || K)
 * 各参数按 SSH string 编码（uint32 长度 + 数据）；K 传入已编码的 mpint。 */
int ssh_kex_crypto_hash_sha256(const char *v_c, const char *v_s,
                        const uint8_t *i_c, int i_c_len,
                        const uint8_t *i_s, int i_s_len,
                        const uint8_t *k_s, int k_s_len,
                        const uint8_t *q_c, int q_c_len,
                        const uint8_t *q_s, int q_s_len,
                        const uint8_t *k_mpint, int k_mpint_len,
                        uint8_t out[32]);

/* KDF：out = HASH(K || H || letter || session_id)（超过 32 字节时按 RFC 扩展） */
int ssh_kex_crypto_derive_sha256(const uint8_t *k_mpint, int k_mpint_len,
                          const uint8_t *h, int h_len,
                          const uint8_t session_id[32],
                          uint8_t letter,
                          uint8_t *out, int out_len);

/* curve25519 临时密钥对：priv 随机 32 字节，pub = X25519(priv, 9) */
int ssh_kex_crypto_curve25519_keypair(uint8_t priv[32], uint8_t pub[32]);

/* 共享密钥：K = X25519(priv, peer_pub)，输出为 mpint 编码（含长度前缀） */
int ssh_kex_crypto_curve25519_shared_mpint(const uint8_t priv[32],
                                const uint8_t peer_pub[32],
                                uint8_t *out_mpint, int cap, int *out_len);

#endif

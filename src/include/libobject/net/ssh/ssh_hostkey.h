#ifndef __LIBOBJECT_NET_SSH_HOSTKEY_H__
#define __LIBOBJECT_NET_SSH_HOSTKEY_H__

#include <libobject/basic_types.h>
#include <libobject/crypto/Sign.h>

/*
 * SSH 主机密钥 / 签名 blob（RFC 4253 §6.6、RFC 5656/8332 的 key blob 格式）。
 *
 * 主机密钥 blob：
 *   ssh-ed25519 : string "ssh-ed25519", string pub(32)
 *   ssh-rsa     : string "ssh-rsa", mpint e, mpint n
 * 签名 blob：
 *   string <alg>, string <signature>
 *
 * 解析结果中的指针指向输入 blob，调用方需保证 blob 在验证期间有效。
 */

int ssh_hostkey_decode(const uint8_t *blob, int blob_len,
                       sign_key_t *key, char *alg, int alg_cap);

int ssh_hostkey_signature_decode(const uint8_t *blob, int len,
                         char *alg, int alg_cap,
                         const uint8_t **sig, int *sig_len);

/* 验证 KEX 签名：sig_blob 的算法名决定哈希（ssh-ed25519 / rsa-sha2-256/512）。
 * 返回 1=有效；负值=失败（不支持的算法、格式错误、验签失败）。 */
int ssh_hostkey_verify(const uint8_t *k_s, int k_s_len,
                       const uint8_t *sig_blob, int sig_blob_len,
                       const uint8_t *h, int h_len);

#endif

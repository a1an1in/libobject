#ifndef __LIBOBJECT_NET_SSH_KEYFILE_H__
#define __LIBOBJECT_NET_SSH_KEYFILE_H__

#include <libobject/basic_types.h>

/*
 * 未加密的 OpenSSH 私钥文件解析（-----BEGIN OPENSSH PRIVATE KEY-----）。
 * 首版支持 Ed25519；pub_blob 可直接用于 publickey 认证。
 */

#define SSH_KEYFILE_TYPE_MAX  64
#define SSH_KEYFILE_PUB_MAX   256

typedef struct ssh_private_key_s {
    char type[SSH_KEYFILE_TYPE_MAX];
    uint8_t pub[32];
    int pub_len;
    uint8_t priv[64];           /* Ed25519: seed || pub */
    int priv_len;

    uint8_t pub_blob[SSH_KEYFILE_PUB_MAX];
    int pub_blob_len;
} ssh_private_key_t;

/* 成功返回 1；文件/格式/加密私钥返回负值 */
int ssh_keyfile_load(const char *path, ssh_private_key_t *key);

#endif

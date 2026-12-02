#ifndef __LIBOBJECT_CRYPTO_AKCIPHER_RSA_H__
#define __LIBOBJECT_CRYPTO_AKCIPHER_RSA_H__

#include <libobject/crypto/Akcipher.h>

/*
 * RSA 非对称加解密（Akcipher 实现，PKCS#1 v1.5）。
 *
 * 用法：
 *   cipher = object_new(alloc, "AkcipherRsa", NULL);
 *   cipher->generate_keys(cipher, 1024);
 *   cipher->encrypt(cipher, AKCIPHER_KEY_TYPE_PUBLIC, in, in_len, out, &out_len);
 *   cipher->decrypt(cipher, AKCIPHER_KEY_TYPE_PRIVATE, out, out_len, plain, &plain_len);
 *
 * 密钥以 akcipher_rsa_key_t 表示：
 *   - 公钥：n, e
 *   - 私钥：n, e, d
 * 密钥由 cipher 持有，get_*_key 返回的指针在 cipher 生命周期内有效。
 */

#define AKCIPHER_RSA_MIN_BITS      512
#define AKCIPHER_RSA_MAX_BITS      4096
#define AKCIPHER_RSA_DEFAULT_BITS  1024

typedef struct akcipher_rsa_key_s {
    uint8_t *n;
    int n_len;
    uint8_t *e;
    int e_len;
    uint8_t *d;          /* 公钥为 NULL */
    int d_len;
} akcipher_rsa_key_t;

typedef struct AkcipherRsa_s AkcipherRsa;

struct AkcipherRsa_s {
    Akcipher parent;

    int (*construct)(AkcipherRsa *, char *);
    int (*deconstruct)(AkcipherRsa *);

    /* virtual methods reimplement */
    int (*generate_keys)(AkcipherRsa *, int key_len);
    int (*get_public_key)(AkcipherRsa *, void **key);
    int (*get_private_key)(AkcipherRsa *, void **key);
    int (*compare_keys)(AkcipherRsa *, void *key1, void *key2);
    int (*encrypt)(AkcipherRsa *, akcipher_key_type_e type,
                   const u8 *in, const u32 in_len,
                   u8 *out, u32 *out_len);
    int (*decrypt)(AkcipherRsa *, akcipher_key_type_e type,
                   const u8 *in, const u32 in_len,
                   u8 *out, u32 *out_len);

    /* attribs */
    akcipher_rsa_key_t pub;
    akcipher_rsa_key_t priv;
    int has_keys;
};

#endif

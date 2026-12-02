#ifndef __LIBOBJECT_CRYPTO_SIGN_H__
#define __LIBOBJECT_CRYPTO_SIGN_H__

#include <libobject/core/Obj.h>

/*
 * 签名/验签统一门面（Obj 类，按算法分派到具体实现）。
 *
 * 用法（与 Skcipher 的风格一致）：
 *   sign = object_new(allocator, "Sign", NULL);
 *   sign->set_alg(sign, "rsa-sha256");   // 或 rsa-sha512 / ed25519
 *   sign->verify(sign, &key, msg, msg_len, sig, sig_len);
 *
 * 底层实现：
 *   rsa-sha256/512 -> rsa_pkcs1.c（BN + PKCS#1 v1.5）
 *   ed25519        -> ed25519.c（RFC 8032）
 */

#define SIGN_ALG_NONE       0
#define SIGN_ALG_RSA_SHA256 1
#define SIGN_ALG_RSA_SHA512 2
#define SIGN_ALG_ED25519    3
#define SIGN_ALG_DSA_SHA1   4
#define SIGN_ALG_DSA_SHA256 5

#define SIGN_KEY_RSA_PUBLIC      1
#define SIGN_KEY_RSA_PRIVATE     2
#define SIGN_KEY_ED25519_PUBLIC  3
#define SIGN_KEY_ED25519_PRIVATE 4
#define SIGN_KEY_DSA_PUBLIC      5
#define SIGN_KEY_DSA_PRIVATE     6

typedef struct sign_key_s {
    int type;              /* SIGN_KEY_* */

    /* RSA：公钥 n/e，私钥 n/d（大端字节串） */
    const uint8_t *n;
    int n_len;
    const uint8_t *e;
    int e_len;
    const uint8_t *d;
    int d_len;

    /* Ed25519：公钥 32 字节，私钥 64 字节（seed||pub） */
    const uint8_t *pub;
    int pub_len;
    const uint8_t *priv;
    int priv_len;

    /* DSA：域参数 p/q/g，公钥 y，私钥 x（均为大端字节串） */
    const uint8_t *p;
    int p_len;
    const uint8_t *q;
    int q_len;
    const uint8_t *g;
    int g_len;
    const uint8_t *y;
    int y_len;
    const uint8_t *x;
    int x_len;
} sign_key_t;

typedef struct Sign_s Sign;

struct Sign_s {
    Obj parent;

    int (*construct)(Sign *, char *);
    int (*deconstruct)(Sign *);

    /*virtual methods reimplement*/
    int (*set)(Sign *, char *attrib, void *value);
    void *(*get)(Sign *, char *attrib);
    int (*set_alg)(Sign *, char *name);
    int (*verify)(Sign *, const sign_key_t *key,
                  const uint8_t *msg, int msg_len,
                  const uint8_t *sig, int sig_len);
    int (*sign)(Sign *, const sign_key_t *key,
                const uint8_t *msg, int msg_len,
                uint8_t *sig, int *sig_len);

    /* attribs */
    int alg;               /* SIGN_ALG_* */
};

#endif

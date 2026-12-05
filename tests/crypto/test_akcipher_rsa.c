/**
 * @file test_akcipher_rsa.c
 * @Synopsis  AkcipherRsa：密钥生成 + PKCS#1 v1.5 加解密往返
 */
#include <string.h>
#include <stdlib.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/crypto/AkcipherRsa.h>
#include "../test_log.h"

#define RSA_TEST_BITS 1024

static int test_akcipher_rsa(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    Akcipher *cipher = NULL;
    akcipher_rsa_key_t *pub = NULL, *priv = NULL;
    const char *msg = "libobject rsa pkcs1 test";
    uint8_t enc[512], dec[512], ciphertext[512], tampered[512];
    uint8_t too_long[512];
    u32 enc_len, dec_len, ct_len;
    void *key = NULL;
    int ret = 0;

    TRY {
        test_log_disable_errors();
        cipher = object_new(allocator, "AkcipherRsa", NULL);
        THROW_IF(cipher == NULL, -1);

        EXEC(cipher->generate_keys(cipher, RSA_TEST_BITS));

        key = NULL;
        EXEC(cipher->get_public_key(cipher, &key));
        pub = (akcipher_rsa_key_t *)key;
        THROW_IF(pub == NULL || pub->n == NULL || pub->n_len < 64, -1);
        THROW_IF(pub->e == NULL || pub->e_len != 3, -1);

        key = NULL;
        EXEC(cipher->get_private_key(cipher, &key));
        priv = (akcipher_rsa_key_t *)key;
        THROW_IF(priv == NULL || priv->n == NULL || priv->d == NULL, -1);
        THROW_IF(priv->n_len != pub->n_len, -1);
        THROW_IF(memcmp(priv->n, pub->n, (size_t)pub->n_len) != 0, -1);

        THROW_IF(cipher->compare_keys(cipher, pub, pub) != 1, -1);
        THROW_IF(cipher->compare_keys(cipher, priv, priv) != 1, -1);
        THROW_IF(cipher->compare_keys(cipher, pub, priv) != 1, -1);

        /* 正常往返 */
        enc_len = sizeof(enc);
        EXEC(cipher->encrypt(cipher, AKCIPHER_KEY_TYPE_PUBLIC,
                             (const u8 *)msg, (u32)strlen(msg),
                             enc, &enc_len));
        THROW_IF((int)enc_len != pub->n_len, -1);

        memcpy(ciphertext, enc, enc_len);
        ct_len = enc_len;

        dec_len = sizeof(dec);
        EXEC(cipher->decrypt(cipher, AKCIPHER_KEY_TYPE_PRIVATE,
                             enc, enc_len, dec, &dec_len));
        THROW_IF(dec_len != (u32)strlen(msg), -1);
        THROW_IF(memcmp(dec, msg, dec_len) != 0, -1);

        /* 空消息 */
        enc_len = sizeof(enc);
        EXEC(cipher->encrypt(cipher, AKCIPHER_KEY_TYPE_PUBLIC,
                             (const u8 *)"", 0, enc, &enc_len));
        dec_len = sizeof(dec);
        EXEC(cipher->decrypt(cipher, AKCIPHER_KEY_TYPE_PRIVATE,
                             enc, enc_len, dec, &dec_len));
        THROW_IF(dec_len != 0, -1);

        /* 类型错误：DSA 式用法要显式失败 */
        enc_len = sizeof(enc);
        THROW_IF(cipher->encrypt(cipher, AKCIPHER_KEY_TYPE_PRIVATE,
                                 (const u8 *)msg, (u32)strlen(msg),
                                 enc, &enc_len) > 0, -1);
        dec_len = sizeof(dec);
        THROW_IF(cipher->decrypt(cipher, AKCIPHER_KEY_TYPE_PUBLIC,
                                 ciphertext, ct_len, dec, &dec_len) > 0, -1);

        /* 明文过长：k - 11 是上限 */
        THROW_IF(pub->n_len <= 11, -1);
        memset(too_long, 'A', sizeof(too_long));
        enc_len = sizeof(enc);
        THROW_IF(cipher->encrypt(cipher, AKCIPHER_KEY_TYPE_PUBLIC,
                                 too_long, (u32)(pub->n_len - 10),
                                 enc, &enc_len) > 0, -1);

        /* 篡改密文：padding 校验必须失败 */
        memcpy(tampered, ciphertext, ct_len);
        tampered[ct_len - 1] ^= 0x01;
        dec_len = sizeof(dec);
        THROW_IF(cipher->decrypt(cipher, AKCIPHER_KEY_TYPE_PRIVATE,
                                 tampered, ct_len, dec, &dec_len) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "akcipher rsa test failed");
    } FINALLY {
        test_log_enable_errors();
        object_destroy(cipher);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_akcipher_rsa);

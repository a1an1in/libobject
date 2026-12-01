/**
 * @file test_aes_ctr.c
 * @Synopsis  AES-CTR KAT（NIST SP 800-38A F.5.1 / F.5.3）
 *
 * 走 Skcipher 框架的公开用法（与 CBC/ECB 一致）：
 *   object_new("Skcipher") -> set_algo("Ctr(Aes)") -> set_key -> set_iv -> encrypt/decrypt
 * 同时验证 CTR 的流式语义：同一对象多次 encrypt 等价于一次。
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/crypto/Skcipher.h>

static int __hex2bin(const char *hex, uint8_t *out, int out_size)
{
    int i, len = (int)strlen(hex) / 2;

    if (len > out_size) return -1;
    for (i = 0; i < len; i++) {
        unsigned int v;
        if (sscanf(hex + i * 2, "%2x", &v) != 1) return -1;
        out[i] = (uint8_t)v;
    }

    return len;
}

static int __check_ctr(int key_len, const char *key_hex, const char *iv_hex,
                       const char *in_hex, const char *expect_hex, int chunk)
{
    uint8_t key[32], iv[16], in[64], expect[64], out[64];
    allocator_t *allocator = allocator_get_default_instance();
    Skcipher *sk = NULL;
    int in_len, expect_len, i, ret;

    TRY {
        THROW_IF(__hex2bin(key_hex, key, sizeof(key)) != key_len, -1);
        THROW_IF(__hex2bin(iv_hex, iv, sizeof(iv)) != 16, -1);
        in_len = __hex2bin(in_hex, in, sizeof(in));
        THROW_IF(in_len <= 0, -1);
        expect_len = __hex2bin(expect_hex, expect, sizeof(expect));
        THROW_IF(expect_len != in_len, -1);

        sk = object_new(allocator, "Skcipher", NULL);
        THROW_IF(sk == NULL, -1);
        EXEC(sk->set_algo(sk, "Ctr(Aes)"));
        EXEC(sk->set_key(sk, (char *)key, (void *)(unsigned long long)key_len));
        EXEC(sk->set_iv(sk, (void *)iv));

        /* 按 chunk 切片，验证流式语义（计数器跨调用延续） */
        for (i = 0; i < in_len; i += chunk) {
            int n = (in_len - i < chunk) ? (in_len - i) : chunk;
            u32 out_len = 0;

            EXEC(sk->encrypt(sk, in + i, (u32)n, out + i, &out_len));
            THROW_IF((int)out_len != n, -1);
        }
        THROW_IF(memcmp(out, expect, in_len) != 0, -1);

        /* 解密路径：重新设置 IV 后应还原明文（CTR 加解密同构） */
        EXEC(sk->set_iv(sk, (void *)iv));
        {
            u32 out_len = 0;
            uint8_t back[64];

            EXEC(sk->decrypt(sk, out, (u32)in_len, back, &out_len));
            THROW_IF((int)out_len != in_len, -1);
            THROW_IF(memcmp(back, in, in_len) != 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "aes-ctr mismatch, key_len:%d chunk:%d", key_len, chunk);
    } FINALLY {
        object_destroy(sk);
    }

    return ret;
}

static int test_aes_ctr(TEST_ENTRY *entry, void *argc, void *argv)
{
    /* NIST SP 800-38A F.5.1：AES-128-CTR */
    const char *key128 = "2b7e151628aed2a6abf7158809cf4f3c";
    const char *iv     = "f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff";
    const char *plain  = "6bc1bee22e409f96e93d7e117393172a"
                         "ae2d8a571e03ac9c9eb76fac45af8e51"
                         "30c81c46a35ce411e5fbc1191a0a52ef"
                         "f69f2445df4f9b17ad2b417be66c3710";
    const char *c128   = "874d6191b620e3261bef6864990db6ce"
                         "9806f66b7970fdff8617187bb9fffdff"
                         "5ae4df3edbd5d35e5b4f09020db03eab"
                         "1e031dda2fbe03d1792170a0f3009cee";
    /* NIST SP 800-38A F.5.3：AES-256-CTR */
    const char *key256 = "603deb1015ca71be2b73aef0857d7781"
                         "1f352c073b6108d72d9810a30914dff4";
    const char *c256   = "601ec313775789a5b7a7f504bbf3d228"
                         "f443e3ca4d62b59aca84e990cacaf5c5"
                         "2b0930daa23de94ce87017ba2d84988d"
                         "dfc9c58db67aada613c2dd08457941a6";
    int ret = 0;

    TRY {
        /* 整块 / 逐分组 / 非对齐切片（都必须是块大小的整数倍） */
        EXEC(ret = __check_ctr(16, key128, iv, plain, c128, 64));
        EXEC(ret = __check_ctr(16, key128, iv, plain, c128, 16));
        EXEC(ret = __check_ctr(16, key128, iv, plain, c128, 32));
        EXEC(ret = __check_ctr(32, key256, iv, plain, c256, 64));
        EXEC(ret = __check_ctr(32, key256, iv, plain, c256, 48));
    } CATCH (ret) {
    }

    return ret;
}
REGISTER_TEST_FUNC(test_aes_ctr);

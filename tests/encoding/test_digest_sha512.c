/**
 * @file test_digest_sha512.c
 * @Synopsis  SHA-512 KAT（FIPS 180-4），走 Digest 框架的公开接口
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/encoding/Digest_Sha512.h>

typedef struct {
    const char *msg;
    int         msg_len;
    const char *expect;      /* 128 hex chars */
} sha512_case_t;

static int __digest_hex(Digest *digest, const char *msg, int msg_len,
                        char *hex, int hex_size)
{
    uint8_t out[64] = {0};
    int i, ret = 0;

    TRY {
        THROW_IF(hex_size < 129, -1);
        EXEC(digest->init(digest));
        if (msg_len > 0) {
            EXEC(digest->update(digest, msg, (unsigned int)msg_len));
        }
        EXEC(digest->final(digest, out, sizeof(out)));

        hex[0] = '\0';
        for (i = 0; i < 64; i++) {
            sprintf(hex + strlen(hex), "%02x", out[i]);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "digest sha512 failed");
    }

    return ret;
}

static int test_digest_sha512(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    static const sha512_case_t cases[] = {
        { "", 0,
          "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce"
          "47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e" },
        { "abc", 3,
          "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
          "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f" },
        { "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
          "hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu", 112,
          "8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018"
          "501d289e4900f7e4331b99dec4b5433ac7d329eeb6dd26545e96e55b874be909" },
    };
    char hex[129];
    Digest *digest = NULL;
    unsigned int i;
    int ret;

    TRY {
        digest = object_new(allocator, "Digest_Sha512", NULL);
        THROW_IF(digest == NULL, -1);

        for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            EXEC(__digest_hex(digest, cases[i].msg, cases[i].msg_len,
                              hex, sizeof(hex)));
            THROW_IF(assert_equal(hex, (void *)cases[i].expect,
                                  strlen(cases[i].expect)) != 1, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "expect:%s result:%s", cases[i].expect, hex);
    } FINALLY {
        object_destroy(digest);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_digest_sha512);

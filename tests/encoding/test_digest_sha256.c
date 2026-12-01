/**
 * @file test_digest_sha256.c
 * @Synopsis  SHA-256 KAT（FIPS 180-4），走 Digest 框架的公开接口
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/encoding/Digest_Sha256.h>

typedef struct {
    const char *msg;
    int         msg_len;
    const char *expect;      /* 64 hex chars */
} sha256_case_t;

static int __digest_hex(Digest *digest, const char *msg, int msg_len,
                        char *hex, int hex_size)
{
    uint8_t out[32] = {0};
    int i, ret = 0;

    TRY {
        THROW_IF(hex_size < 65, -1);
        EXEC(digest->init(digest));
        if (msg_len > 0) {
            EXEC(digest->update(digest, msg, (unsigned int)msg_len));
        }
        EXEC(digest->final(digest, out, sizeof(out)));

        hex[0] = '\0';
        for (i = 0; i < 32; i++) {
            sprintf(hex + strlen(hex), "%02x", out[i]);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "digest sha256 failed");
    }

    return ret;
}

static int test_digest_sha256(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    static const sha256_case_t cases[] = {
        { "", 0,
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" },
        { "abc", 3,
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" },
        { "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56,
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" },
    };
    char hex[65];
    Digest *digest = NULL;
    unsigned int i;
    int ret;

    TRY {
        digest = object_new(allocator, "Digest_Sha256", NULL);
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
REGISTER_TEST_FUNC(test_digest_sha256);

/* 增量更新：逐字节喂入应与一次性喂入结果相同（覆盖 buffer 拼接路径） */
static int test_digest_sha256_incremental(TEST_ENTRY *entry, void *argc, void *argv)
{
    allocator_t *allocator = allocator_get_default_instance();
    const char *msg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    const char *expect =
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1";
    uint8_t out[32] = {0};
    char hex[65] = {0};
    Digest *digest = NULL;
    int i, ret;

    TRY {
        digest = object_new(allocator, "Digest_Sha256", NULL);
        THROW_IF(digest == NULL, -1);
        EXEC(digest->init(digest));
        for (i = 0; i < (int)strlen(msg); i++) {
            EXEC(digest->update(digest, msg + i, 1));
        }
        EXEC(digest->final(digest, out, sizeof(out)));
        for (i = 0; i < 32; i++) {
            sprintf(hex + strlen(hex), "%02x", out[i]);
        }
        THROW_IF(assert_equal(hex, (void *)expect, strlen(expect)) != 1, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "expect:%s result:%s", expect, hex);
    } FINALLY {
        object_destroy(digest);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_digest_sha256_incremental);

/**
 * @file test_hmac.c
 * @Synopsis  HMAC-SHA256/SHA512 KAT（RFC 4231）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/encoding/Hmac.h>

static void __to_hex(const uint8_t *in, int len, char *out)
{
    int i;

    out[0] = '\0';
    for (i = 0; i < len; i++) {
        sprintf(out + strlen(out), "%02x", in[i]);
    }
}

static int test_hmac_sha256(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t key[131];
    uint8_t out[32];
    char hex[65];
    const char *data;
    const char *expect;
    int ret;

    TRY {
        /* RFC 4231 case 1：key=0x0b*20, data="Hi There" */
        memset(key, 0x0b, 20);
        data = "Hi There";
        expect = "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7";
        EXEC(hmac_sha256(key, 20, (const uint8_t *)data, (int)strlen(data), out));
        __to_hex(out, 32, hex);
        THROW_IF(assert_equal(hex, (void *)expect, strlen(expect)) != 1, -1);

        /* RFC 4231 case 2：key="Jefe" */
        data = "what do ya want for nothing?";
        expect = "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843";
        EXEC(hmac_sha256((const uint8_t *)"Jefe", 4,
                         (const uint8_t *)data, (int)strlen(data), out));
        __to_hex(out, 32, hex);
        THROW_IF(assert_equal(hex, (void *)expect, strlen(expect)) != 1, -1);

        /* RFC 4231 case 6：key=0xaa*131（超长 key，先 H(key)） */
        memset(key, 0xaa, sizeof(key));
        data = "Test Using Larger Than Block-Size Key - Hash Key First";
        expect = "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54";
        EXEC(hmac_sha256(key, sizeof(key),
                         (const uint8_t *)data, (int)strlen(data), out));
        __to_hex(out, 32, hex);
        THROW_IF(assert_equal(hex, (void *)expect, strlen(expect)) != 1, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "expect:%s result:%s", expect, hex);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_hmac_sha256);

static int test_hmac_sha512(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t key[20];
    uint8_t out[64];
    char hex[129];
    const char *expect =
        "87aa7cdea5ef619d4ff0b4241a1d6cb02379f4e2ce4ec2787ad0b30545e17cde"
        "daa833b7d6b8a702038b274eaea3f4e4be9d914eeb61f1702e696c203a126854";
    int ret;

    TRY {
        /* RFC 4231 case 1 的 SHA-512 版本 */
        memset(key, 0x0b, sizeof(key));
        EXEC(hmac_sha512(key, sizeof(key),
                         (const uint8_t *)"Hi There", 8, out));
        __to_hex(out, 64, hex);
        THROW_IF(assert_equal(hex, (void *)expect, strlen(expect)) != 1, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "expect:%s result:%s", expect, hex);
    }

    return ret;
}
REGISTER_TEST_FUNC(test_hmac_sha512);

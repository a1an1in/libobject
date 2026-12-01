/**
 * @file test_x25519.c
 * @Synopsis  X25519 KAT（RFC 7748 §5.2 / §6.1）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/crypto/X25519.h>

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

static int __x25519_check(const char *scalar_hex, const char *point_hex,
                          const char *expect_hex)
{
    uint8_t scalar[32], point[32], expect[32], out[32];
    int ret = 0;

    TRY {
        THROW_IF(__hex2bin(scalar_hex, scalar, 32) != 32, -1);
        THROW_IF(__hex2bin(point_hex, point, 32) != 32, -1);
        THROW_IF(__hex2bin(expect_hex, expect, 32) != 32, -1);
        EXEC(x25519(out, scalar, point));
        THROW_IF(memcmp(out, expect, 32) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "x25519 mismatch");
    }

    return ret;
}

static int test_x25519(TEST_ENTRY *entry, void *argc, void *argv)
{
    int ret = 0;

    TRY {
        /* RFC 7748 §5.2 向量 1 */
        EXEC(ret = __x25519_check(
            "a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4",
            "e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c",
            "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552"));

        /* RFC 7748 §5.2 向量 2 */
        EXEC(ret = __x25519_check(
            "4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d",
            "e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493",
            "95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957"));
    } CATCH (ret) {
    }

    return ret;
}
REGISTER_TEST_FUNC(test_x25519);

static int test_x25519_dh(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t alice_priv[32], bob_priv[32];
    uint8_t alice_pub[32], bob_pub[32];
    uint8_t s1[32], s2[32];
    uint8_t expect[32];
    int ret = 0;

    TRY {
        /* RFC 7748 §6.1：Alice/Bob 公私钥与共享密钥 */
        THROW_IF(__hex2bin("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a",
                           alice_priv, 32) != 32, -1);
        THROW_IF(__hex2bin("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb",
                           bob_priv, 32) != 32, -1);

        EXEC(x25519_base(alice_pub, alice_priv));
        EXEC(x25519_base(bob_pub, bob_priv));

        THROW_IF(__hex2bin("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a",
                           expect, 32) != 32, -1);
        THROW_IF(memcmp(alice_pub, expect, 32) != 0, -1);
        THROW_IF(__hex2bin("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f",
                           expect, 32) != 32, -1);
        THROW_IF(memcmp(bob_pub, expect, 32) != 0, -1);

        EXEC(x25519(s1, alice_priv, bob_pub));
        EXEC(x25519(s2, bob_priv, alice_pub));
        THROW_IF(memcmp(s1, s2, 32) != 0, -1);

        THROW_IF(__hex2bin("4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742",
                           expect, 32) != 32, -1);
        THROW_IF(memcmp(s1, expect, 32) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "x25519 dh mismatch");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_x25519_dh);

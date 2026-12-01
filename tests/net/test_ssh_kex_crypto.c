/**
 * @file test_ssh_kex_crypto.c
 * @Synopsis  SSH KEX 密码学辅助测试（wire / exchange hash / KDF / curve25519）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_wire.h>
#include <libobject/net/ssh/ssh_kex_crypto.h>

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

static int __check_hex(const uint8_t *buf, int len, const char *expect_hex)
{
    uint8_t expect[512];
    int n = __hex2bin(expect_hex, expect, sizeof(expect));

    if (n != len) {
        return 0;
    }

    return memcmp(buf, expect, (size_t)len) == 0;
}

static int test_ssh_wire(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t buf[64];
    int off, ret = 0;

    TRY {
        off = 0;
        EXEC(ssh_wire_put_u32(buf, sizeof(buf), &off, 0x01020304u));
        THROW_IF(!__check_hex(buf, off, "01020304"), -1);

        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off,
                                 (const uint8_t *)"abc", 3));
        THROW_IF(!__check_hex(buf, off, "00000003616263"), -1);

        /* mpint：0 */
        off = 0;
        EXEC(ssh_wire_put_mpint(buf, sizeof(buf), &off, (const uint8_t *)"", 0));
        THROW_IF(!__check_hex(buf, off, "00000000"), -1);

        /* mpint：0x1234 */
        off = 0;
        EXEC(ssh_wire_put_mpint(buf, sizeof(buf), &off,
                                (const uint8_t *)"\x12\x34", 2));
        THROW_IF(!__check_hex(buf, off, "000000021234"), -1);

        /* mpint：0x80 需要补 0x00 */
        off = 0;
        EXEC(ssh_wire_put_mpint(buf, sizeof(buf), &off,
                                (const uint8_t *)"\x80", 1));
        THROW_IF(!__check_hex(buf, off, "000000020080"), -1);

        /* mpint：去前导零 */
        off = 0;
        EXEC(ssh_wire_put_mpint(buf, sizeof(buf), &off,
                                (const uint8_t *)"\x00\x00\x12\x34", 4));
        THROW_IF(!__check_hex(buf, off, "000000021234"), -1);

        /* 缓冲不足 */
        off = 0;
        THROW_IF(ssh_wire_put_string(buf, 4, &off, (const uint8_t *)"abc", 3) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh wire encode failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_wire);

static void __fill_inputs(uint8_t *i_c, uint8_t *i_s, uint8_t *k_s,
                          uint8_t *q_c, uint8_t *q_s)
{
    int i;

    for (i = 0; i < 32; i++) {
        i_c[i] = (uint8_t)(i + 1);
        i_s[i] = (uint8_t)(i + 33);
        k_s[i] = (uint8_t)(0x80 + i);
        q_c[i] = (uint8_t)(0x10 + i);
        q_s[i] = (uint8_t)(0x40 + i);
    }
}

static int test_ssh_kex_hash(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t i_c[32], i_s[32], k_s[32], q_c[32], q_s[32];
    uint8_t k_mpint[16];
    uint8_t h[32];
    const char *expect =
        "85d85b37e03c9cd67e1c6de0ab66f1fa095dda1cf695ddfe7fe1b3e8aa82d6e6";
    int ret = 0;

    TRY {
        __fill_inputs(i_c, i_s, k_s, q_c, q_s);
        THROW_IF(__hex2bin("000000081234567890abcdef", k_mpint, sizeof(k_mpint)) != 12, -1);

        EXEC(ssh_kex_hash_sha256("SSH-2.0-test", "SSH-2.0-server",
                                 i_c, 32, i_s, 32, k_s, 32,
                                 q_c, 32, q_s, 32, k_mpint, 12, h));
        THROW_IF(!__check_hex(h, 32, expect), -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh kex hash mismatch");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_kex_hash);

static int test_ssh_kex_derive(TEST_ENTRY *entry, void *argc, void *argv)
{
    static const struct {
        uint8_t letter;
        const char *expect;
    } cases[] = {
        { 'A', "bc97c55509f43b40d9bfd0b91e431cf159835e5dadd25f6500d661d9ddaff69a" },
        { 'B', "8302c93fbbb5cd8ee31799b6d83078d69f78bb3ce84e837251108d6bc0cb72c6" },
        { 'C', "592c76e2befec7de903fca05b2ee679966b563358a4e0b123e2517bff1fa0c3f" },
        { 'D', "5a8feb1a0b0f3ac1703bc16e986ec018767bfa543ab5b2684b1e809b1994b57b" },
        { 'E', "e9341e2ffc69a632d8c97c21e6d83724e0ae3893830a23f13d4ed640a7e7df9f" },
        { 'F', "852f61de831410e87ded75f0ac77f09bdd6947b956b6bca35680d4ecd5eb387c" },
    };
    uint8_t h[32], k_mpint[16], out[32];
    unsigned int i;
    int ret = 0;

    TRY {
        THROW_IF(__hex2bin("85d85b37e03c9cd67e1c6de0ab66f1fa095dda1cf695ddfe7fe1b3e8aa82d6e6",
                           h, 32) != 32, -1);
        THROW_IF(__hex2bin("000000081234567890abcdef", k_mpint, sizeof(k_mpint)) != 12, -1);

        for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            EXEC(ssh_kex_derive_sha256(k_mpint, 12, h, 32, h, cases[i].letter,
                                       out, sizeof(out)));
            THROW_IF(!__check_hex(out, 32, cases[i].expect), -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh kex derive mismatch");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_kex_derive);

static int test_ssh_curve25519(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t alice_priv[32], alice_pub[32], expect_pub[32];
    uint8_t bob_pub[32];
    uint8_t out[64];
    int out_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(__hex2bin("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a",
                           alice_priv, 32) != 32, -1);
        THROW_IF(__hex2bin("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a",
                           expect_pub, 32) != 32, -1);
        THROW_IF(__hex2bin("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f",
                           bob_pub, 32) != 32, -1);

        /* 固定私钥 -> RFC 7748 Alice 公钥 */
        EXEC(x25519_base(alice_pub, alice_priv));
        THROW_IF(memcmp(alice_pub, expect_pub, 32) != 0, -1);

        /* 与 Bob 公钥的共享密钥（mpint，大端、小端输入转换） */
        EXEC(ssh_curve25519_shared_mpint(alice_priv, bob_pub, out, sizeof(out), &out_len));
        THROW_IF(!__check_hex(out, out_len,
            "000000204217161e3c9bf076339ed147c9217ee0250f3580f43b8e72e12dcea45b9d5d4a"), -1);

        /* 随机密钥对可用（两次不同） */
        {
            uint8_t p1[32], q1[32], p2[32], q2[32];

            EXEC(ssh_curve25519_keypair(p1, q1));
            EXEC(ssh_curve25519_keypair(p2, q2));
            THROW_IF(memcmp(p1, p2, 32) == 0, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh curve25519 failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_curve25519);

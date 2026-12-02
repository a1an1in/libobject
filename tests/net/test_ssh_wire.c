/**
 * @file test_ssh_wire.c
 * @Synopsis  ssh_wire 编解码（encode/decode）对称性与边界测试
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_wire.h>

static int test_ssh_wire_codec(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t buf[64];
    const uint8_t *s = NULL;
    int s_len = 0;
    char cstr[16];
    uint8_t u8 = 0;
    uint32_t u32 = 0;
    int off, ret = 0;

    TRY {
        /* u8 roundtrip */
        off = 0;
        EXEC(ssh_wire_put_u8(buf, sizeof(buf), &off, 0xa5));
        THROW_IF(off != 1 || buf[0] != 0xa5, -1);
        off = 0;
        EXEC(ssh_wire_get_u8(buf, 1, &off, &u8));
        THROW_IF(off != 1 || u8 != 0xa5, -1);

        /* u32 roundtrip：同时验证大端 */
        off = 0;
        EXEC(ssh_wire_put_u32(buf, sizeof(buf), &off, 0x01020304u));
        THROW_IF(off != 4, -1);
        THROW_IF(memcmp(buf, "\x01\x02\x03\x04", 4) != 0, -1);
        off = 0;
        EXEC(ssh_wire_get_u32(buf, 4, &off, &u32));
        THROW_IF(off != 4 || u32 != 0x01020304u, -1);

        /* string：零拷贝 + 游标 */
        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off,
                                    (const uint8_t *)"abc", 3));
        THROW_IF(off != 7, -1);
        off = 0;
        EXEC(ssh_wire_get_string(buf, 7, &off, &s, &s_len));
        THROW_IF(off != 7 || s_len != 3, -1);
        THROW_IF(memcmp(s, "abc", 3) != 0, -1);
        THROW_IF(s != buf + 4, -1);

        /* 空 string */
        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off, NULL, 0));
        THROW_IF(off != 4, -1);
        off = 0;
        EXEC(ssh_wire_get_string(buf, 4, &off, &s, &s_len));
        THROW_IF(off != 4 || s_len != 0, -1);

        /* cstring：拷贝 + NUL */
        off = 0;
        EXEC(ssh_wire_put_cstring(buf, sizeof(buf), &off, "hello"));
        off = 0;
        EXEC(ssh_wire_get_cstring(buf, sizeof(buf), &off,
                                     cstr, sizeof(cstr)));
        THROW_IF(off != 9 || strcmp(cstr, "hello") != 0, -1);

        /* mpint：0 / 前导零 / 高位 1 */
        off = 0;
        EXEC(ssh_wire_put_mpint(buf, sizeof(buf), &off, NULL, 0));
        off = 0;
        EXEC(ssh_wire_get_mpint(buf, 4, &off, &s, &s_len));
        THROW_IF(s_len != 0, -1);

        off = 0;
        EXEC(ssh_wire_put_mpint(buf, sizeof(buf), &off,
                                   (const uint8_t *)"\x00\x00\x12\x34", 4));
        off = 0;
        EXEC(ssh_wire_get_mpint(buf, 6, &off, &s, &s_len));
        THROW_IF(off != 6 || s_len != 2, -1);
        THROW_IF(memcmp(s, "\x12\x34", 2) != 0, -1);

        off = 0;
        EXEC(ssh_wire_put_mpint(buf, sizeof(buf), &off,
                                   (const uint8_t *)"\x80", 1));
        THROW_IF(off != 6, -1);
        off = 0;
        EXEC(ssh_wire_get_mpint(buf, 6, &off, &s, &s_len));
        THROW_IF(s_len != 1 || s[0] != 0x80, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh wire codec failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_wire_codec);

static int test_ssh_wire_codec_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t buf[16];
    const uint8_t *s = NULL;
    int s_len = 0;
    char cstr[4];
    uint8_t u8 = 0;
    uint32_t u32 = 0;
    int off, ret = 0;

    TRY {
        /* 编码缓冲不足 */
        off = 0;
        THROW_IF(ssh_wire_put_u32(buf, 3, &off, 1) > 0, -1);
        off = 0;
        THROW_IF(ssh_wire_put_string(buf, 6, &off,
                                        (const uint8_t *)"abc", 3) > 0, -1);

        /* 解码截断 */
        off = 0;
        THROW_IF(ssh_wire_get_u8(buf, 0, &off, &u8) > 0, -1);
        off = 0;
        THROW_IF(ssh_wire_get_u32(buf, 3, &off, &u32) > 0, -1);
        THROW_IF(off != 0, -1);

        /* string 长度截断 / 内容截断 / 超长长度 */
        THROW_IF(ssh_wire_get_string(buf, 3, &off, &s, &s_len) > 0, -1);
        off = 0;
        buf[0] = 0; buf[1] = 0; buf[2] = 0; buf[3] = 3;
        buf[4] = 'a'; buf[5] = 'b';
        THROW_IF(ssh_wire_get_string(buf, 6, &off, &s, &s_len) > 0, -1);
        off = 0;
        buf[0] = 0xff; buf[1] = 0xff; buf[2] = 0xff; buf[3] = 0xff;
        THROW_IF(ssh_wire_get_string(buf, 8, &off, &s, &s_len) > 0, -1);

        /* cstring：内嵌 NUL / 缓冲不足 */
        off = 0;
        EXEC(ssh_wire_put_string(buf, sizeof(buf), &off,
                                    (const uint8_t *)"a\0b", 3));
        off = 0;
        THROW_IF(ssh_wire_get_cstring(buf, 7, &off,
                                         cstr, sizeof(cstr)) > 0, -1);
        off = 0;
        buf[0] = 0; buf[1] = 0; buf[2] = 0; buf[3] = 3;
        buf[4] = 'a'; buf[5] = 'b'; buf[6] = 'c';
        THROW_IF(ssh_wire_get_cstring(buf, 7, &off, cstr, 3) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh wire codec negative failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_wire_codec_negative);

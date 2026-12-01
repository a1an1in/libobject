/**
 * @file test_hex.c
 * @Synopsis  十六进制编解码测试
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/encoding/hex.h>

static int test_hex(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t bin[4] = { 0 };
    char hex[16] = { 0 };
    int n, ret = 0;

    TRY {
        /* 解码（大小写都接受） */
        n = hex_decode("00ff10", bin, sizeof(bin));
        THROW_IF(n != 3, -1);
        THROW_IF(bin[0] != 0x00 || bin[1] != 0xff || bin[2] != 0x10, -1);

        n = hex_decode("AaBb", bin, sizeof(bin));
        THROW_IF(n != 2 || bin[0] != 0xaa || bin[1] != 0xbb, -1);

        THROW_IF(hex_decode("", bin, sizeof(bin)) != 0, -1);
        THROW_IF(hex_decode("abc", bin, sizeof(bin)) > 0, -1);      /* 奇数长度 */
        THROW_IF(hex_decode("0g", bin, sizeof(bin)) > 0, -1);       /* 非法字符 */
        THROW_IF(hex_decode("0011", bin, 1) > 0, -1);               /* 缓冲不足 */

        /* 编码（小写） */
        {
            const uint8_t src[3] = { 0x00, 0xff, 0x10 };

            n = hex_encode(src, 3, hex, sizeof(hex));
            THROW_IF(n != 6 || strcmp(hex, "00ff10") != 0, -1);
        }

        n = hex_encode((const uint8_t *)"", 0, hex, sizeof(hex));
        THROW_IF(n != 0 || hex[0] != '\0', -1);
        THROW_IF(hex_encode((const uint8_t *)"\x00", 1, hex, 2) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "hex encode/decode failed");
    }

    return ret;
}
REGISTER_TEST_FUNC(test_hex);

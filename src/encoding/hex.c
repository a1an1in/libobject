/**
 * @file hex.c
 * @Synopsis  十六进制编解码（通用工具）
 */
#include <string.h>
#include <libobject/encoding/hex.h>

static int __nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }

    return -1;
}

int hex_decode(const char *hex, uint8_t *out, int out_size)
{
    int i, len, n;

    if (hex == NULL || out == NULL || out_size < 0) {
        return -1;
    }

    len = (int)strlen(hex);
    if (len % 2 != 0) {
        return -1;
    }
    n = len / 2;
    if (n > out_size) {
        return -1;
    }

    for (i = 0; i < n; i++) {
        int hi = __nibble(hex[i * 2]);
        int lo = __nibble(hex[i * 2 + 1]);

        if (hi < 0 || lo < 0) {
            return -1;
        }
        out[i] = (uint8_t)((hi << 4) | lo);
    }

    return n;
}

int hex_encode(const uint8_t *in, int in_len, char *out, int out_size)
{
    static const char table[] = "0123456789abcdef";
    int i;

    if (in == NULL || out == NULL || in_len < 0) {
        return -1;
    }
    if (out_size < in_len * 2 + 1) {
        return -1;
    }

    for (i = 0; i < in_len; i++) {
        out[i * 2]     = table[in[i] >> 4];
        out[i * 2 + 1] = table[in[i] & 0x0f];
    }
    out[in_len * 2] = '\0';

    return in_len * 2;
}

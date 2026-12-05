/**
 * @file banner.c
 * @Synopsis  SSH 版本串生成/解析（RFC 4253 §4.2）
 */
#include <stdio.h>
#include <string.h>
#include <libobject/net/ssh/ssh_banner.h>

int ssh_banner_format(char *out, int cap, const char *software)
{
    int n;

    if (out == NULL || software == NULL) {
        return -1;
    }

    n = snprintf(out, (size_t)cap, "SSH-2.0-%s\r\n", software);
    if (n < 0 || n >= cap) {
        return -1;
    }

    return n;
}

int ssh_banner_parse(const uint8_t *in, int len, char *out, int cap, int *consumed)
{
    int i = 0;
    int start = 0;
    int end = 0, vlen = 0;
    int ok = 0;

    if (in == NULL || out == NULL || consumed == NULL || len < 0 || cap <= 0) {
        return -1;
    }

    while (i < len) {
        start = i;

        while (i < len && in[i] != '\n') {
            i++;
        }
        if (i >= len) {
            return 0;                          /* 行不完整，等待更多数据 */
        }

        end = i;                               /* 指向 '\n' */
        vlen = end - start;
        if (vlen > 0 && in[end - 1] == '\r') {
            vlen--;
        }

        if (vlen >= 4 && memcmp(in + start, "SSH-", 4) == 0) {
            ok = 0;

            if (vlen >= 8 && memcmp(in + start, "SSH-2.0-", 8) == 0) {
                ok = 1;
            } else if (vlen >= 9 && memcmp(in + start, "SSH-1.99-", 9) == 0) {
                ok = 1;                        /* 兼容协议 2 */
            }
            if (!ok) {
                return -1;
            }
            if (vlen + 1 > cap) {
                return -1;
            }

            memcpy(out, in + start, (size_t)vlen);
            out[vlen] = '\0';
            *consumed = i + 1;

            return vlen;
        }

        i++;                                   /* 跳过 '\n'，继续找 banner */
    }

    return 0;
}

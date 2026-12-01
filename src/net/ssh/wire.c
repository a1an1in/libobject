/**
 * @file wire.c
 * @Synopsis  SSH 线格式编码辅助（RFC 4251 §5）
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_wire.h>

int ssh_wire_put_u32(uint8_t *out, int cap, int *off, uint32_t v)
{
    if (out == NULL || off == NULL || *off < 0 || cap - *off < 4) {
        return -1;
    }

    out[*off]     = (uint8_t)(v >> 24);
    out[*off + 1] = (uint8_t)(v >> 16);
    out[*off + 2] = (uint8_t)(v >> 8);
    out[*off + 3] = (uint8_t)v;
    *off += 4;

    return 1;
}

int ssh_wire_put_string(uint8_t *out, int cap, int *off,
                        const uint8_t *s, int len)
{
    if (out == NULL || off == NULL || (s == NULL && len > 0) || len < 0) {
        return -1;
    }
    if (cap - *off < 4 + len) {
        return -1;
    }

    if (ssh_wire_put_u32(out, cap, off, (uint32_t)len) < 0) {
        return -1;
    }
    if (len > 0) {
        memcpy(out + *off, s, (size_t)len);
        *off += len;
    }

    return 1;
}

int ssh_wire_put_cstring(uint8_t *out, int cap, int *off, const char *s)
{
    if (s == NULL) {
        return -1;
    }

    return ssh_wire_put_string(out, cap, off, (const uint8_t *)s, (int)strlen(s));
}

int ssh_wire_put_mpint(uint8_t *out, int cap, int *off,
                       const uint8_t *be, int len)
{
    int start = 0;
    int vlen, pad;

    if (out == NULL || off == NULL || (be == NULL && len > 0) || len < 0) {
        return -1;
    }

    while (start < len && be[start] == 0) {
        start++;
    }
    vlen = len - start;
    pad = (vlen > 0 && (be[start] & 0x80)) ? 1 : 0;

    if (cap - *off < 4 + pad + vlen) {
        return -1;
    }

    if (ssh_wire_put_u32(out, cap, off, (uint32_t)(pad + vlen)) < 0) {
        return -1;
    }
    if (pad) {
        out[(*off)++] = 0;
    }
    if (vlen > 0) {
        memcpy(out + *off, be + start, (size_t)vlen);
        *off += vlen;
    }

    return 1;
}

/**
 * @file wire.c
 * @Synopsis  SSH 线格式读写辅助（RFC 4251 §5）
 */
#include <string.h>
#include <libobject/net/ssh/ssh_wire.h>

/* 检查 [off, off + n) 是否在 in 内；不修改 off */
static int ssh_wire_need(const uint8_t *in, int in_len, int off, int n)
{
    if (in == NULL || in_len < 0 || off < 0 || off > in_len) {
        return -1;
    }
    if (in_len - off < n) {
        return -1;
    }

    return 1;
}

static int ssh_wire_u32_at(const uint8_t *in, int in_len, int off, uint32_t *v)
{
    if (v == NULL || ssh_wire_need(in, in_len, off, 4) < 0) {
        return -1;
    }

    *v = ((uint32_t)in[off] << 24) | ((uint32_t)in[off + 1] << 16) |
         ((uint32_t)in[off + 2] << 8) | (uint32_t)in[off + 3];

    return 1;
}

int ssh_wire_put_u8(uint8_t *out, int cap, int *off, uint8_t v)
{
    if (out == NULL || off == NULL || *off < 0 || cap < 0 ||
        *off > cap || cap - *off < 1) {
        return -1;
    }

    out[(*off)++] = v;

    return 1;
}

int ssh_wire_put_u32(uint8_t *out, int cap, int *off, uint32_t v)
{
    if (out == NULL || off == NULL || *off < 0 || cap < 0 ||
        *off > cap || cap - *off < 4) {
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
    if (*off < 0 || cap < 0 || *off > cap || len > cap - *off - 4) {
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

    return ssh_wire_put_string(out, cap, off,
                               (const uint8_t *)s, (int)strlen(s));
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

    if (*off < 0 || cap < 0 || *off > cap ||
        vlen > cap - *off - 4 - pad) {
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

int ssh_wire_get_u8(const uint8_t *in, int in_len, int *off, uint8_t *v)
{
    if (off == NULL || v == NULL || *off < 0 || *off > in_len ||
        ssh_wire_need(in, in_len, *off, 1) < 0) {
        return -1;
    }

    *v = in[*off];
    *off += 1;

    return 1;
}

int ssh_wire_get_u32(const uint8_t *in, int in_len, int *off, uint32_t *v)
{
    if (off == NULL || *off < 0 || *off > in_len ||
        ssh_wire_u32_at(in, in_len, *off, v) < 0) {
        return -1;
    }

    *off += 4;

    return 1;
}

int ssh_wire_get_string(const uint8_t *in, int in_len, int *off,
                         const uint8_t **s, int *s_len)
{
    uint32_t len;
    int o;

    if (in == NULL || off == NULL || s == NULL || s_len == NULL ||
        *off < 0 || *off > in_len) {
        return -1;
    }

    o = *off;
    if (ssh_wire_u32_at(in, in_len, o, &len) < 0) {
        return -1;
    }
    o += 4;
    if (len > (uint32_t)(in_len - o)) {
        return -1;
    }

    *s = in + o;
    *s_len = (int)len;
    *off = o + (int)len;

    return 1;
}

int ssh_wire_get_cstring(const uint8_t *in, int in_len, int *off,
                          char *out, int cap)
{
    const uint8_t *s = NULL;
    int s_len = 0;

    if (out == NULL || cap <= 0) {
        return -1;
    }
    if (ssh_wire_get_string(in, in_len, off, &s, &s_len) < 0) {
        return -1;
    }
    if (s_len >= cap || memchr(s, 0, (size_t)s_len) != NULL) {
        return -1;
    }

    memcpy(out, s, (size_t)s_len);
    out[s_len] = '\0';

    return 1;
}

int ssh_wire_get_mpint(const uint8_t *in, int in_len, int *off,
                        const uint8_t **s, int *s_len)
{
    const uint8_t *p = NULL;
    int len = 0;

    if (s == NULL || s_len == NULL) {
        return -1;
    }
    if (ssh_wire_get_string(in, in_len, off, &p, &len) < 0) {
        return -1;
    }

    while (len > 0 && *p == 0) {
        p++;
        len--;
    }

    *s = p;
    *s_len = len;

    return 1;
}

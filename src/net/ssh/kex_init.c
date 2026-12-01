/**
 * @file kex_init.c
 * @Synopsis  SSH KEXINIT（RFC 4253 §7.1）payload 编解码
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_kex.h>

#define KEXINIT_LIST_NUM 10

static void __put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint32_t __get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int __put_string(uint8_t *out, int out_cap, int *off, const char *s)
{
    int len = (int)strlen(s);

    if (len + 4 > out_cap - *off) {
        return -1;
    }
    __put_u32(out + *off, (uint32_t)len);
    memcpy(out + *off + 4, s, (size_t)len);
    *off += 4 + len;

    return 1;
}

static int __get_string(const uint8_t *in, int in_len, int *off,
                        char *out, int out_size)
{
    uint32_t len;

    if (*off + 4 > in_len) {
        return -1;
    }
    len = __get_u32(in + *off);
    *off += 4;
    if (len > (uint32_t)(in_len - *off) || (int)len + 1 > out_size) {
        return -1;
    }
    if (memchr(in + *off, 0, len) != NULL) {
        return -1;                             /* name-list 中不允许 NUL */
    }
    memcpy(out, in + *off, len);
    out[len] = '\0';
    *off += (int)len;

    return 1;
}

int ssh_kexinit_encode(uint8_t *out, int out_cap, int *out_len,
                       const ssh_kexinit_t *init)
{
    const char *lists[KEXINIT_LIST_NUM];
    int off = 0;
    int ret = 0;
    int i;

    TRY {
        THROW_IF(out == NULL || out_len == NULL || init == NULL, -1);
        THROW_IF(out_cap < 16 + 4, -1);

        memcpy(out, init->cookie, 16);
        off = 16;

        lists[0] = init->kex;
        lists[1] = init->hostkey;
        lists[2] = init->enc_c2s;
        lists[3] = init->enc_s2c;
        lists[4] = init->mac_c2s;
        lists[5] = init->mac_s2c;
        lists[6] = init->comp_c2s;
        lists[7] = init->comp_s2c;
        lists[8] = init->lang_c2s;
        lists[9] = init->lang_s2c;

        for (i = 0; i < KEXINIT_LIST_NUM; i++) {
            EXEC(__put_string(out, out_cap, &off, lists[i]));
        }

        if (off + 5 > out_cap) {
            THROW(-1);
        }
        out[off++] = init->first_kex_packet_follows ? 1 : 0;
        __put_u32(out + off, init->reserved);
        off += 4;

        *out_len = off;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kexinit_encode failed");
    }

    return ret;
}

int ssh_kexinit_decode(const uint8_t *in, int in_len, ssh_kexinit_t *init)
{
    char *lists[KEXINIT_LIST_NUM];
    int sizes[KEXINIT_LIST_NUM];
    int off = 0;
    int ret = 0;
    int i;

    TRY {
        THROW_IF(in == NULL || init == NULL, -1);
        THROW_IF(in_len < 16 + 4 + KEXINIT_LIST_NUM * 4 + 5, -1);

        memcpy(init->cookie, in, 16);
        off = 16;

        lists[0] = init->kex;
        lists[1] = init->hostkey;
        lists[2] = init->enc_c2s;
        lists[3] = init->enc_s2c;
        lists[4] = init->mac_c2s;
        lists[5] = init->mac_s2c;
        lists[6] = init->comp_c2s;
        lists[7] = init->comp_s2c;
        lists[8] = init->lang_c2s;
        lists[9] = init->lang_s2c;

        for (i = 0; i < KEXINIT_LIST_NUM; i++) {
            sizes[i] = (i >= 8) ? SSH_KEXINIT_LANG_MAX : SSH_KEXINIT_NAME_MAX;
            EXEC(__get_string(in, in_len, &off, lists[i], sizes[i]));
        }

        THROW_IF(off + 5 > in_len, -1);
        init->first_kex_packet_follows = in[off++];
        init->reserved = __get_u32(in + off);
        off += 4;

        THROW_IF(off != in_len, -1);           /* 必须恰好消费完 */
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kexinit_decode failed");
    }

    return ret;
}

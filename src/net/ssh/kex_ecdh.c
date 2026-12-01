/**
 * @file kex_ecdh.c
 * @Synopsis  curve25519-sha256 的 KEX_ECDH_INIT/REPLY payload 编解码
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_kex_ecdh.h>
#include <libobject/net/ssh/ssh_wire.h>

static uint32_t __get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int __get_string(const uint8_t *in, int in_len, int *off,
                        uint8_t *out, int out_cap, int *out_len)
{
    uint32_t len;

    if (*off + 4 > in_len) {
        return -1;
    }
    len = __get_u32(in + *off);
    *off += 4;
    if ((uint32_t)(in_len - *off) < len || (int)len > out_cap) {
        return -1;
    }
    if (len > 0) {
        memcpy(out, in + *off, len);
    }
    *out_len = (int)len;
    *off += (int)len;

    return 1;
}

int ssh_kex_ecdh_init_encode(uint8_t *out, int cap, int *out_len,
                             const uint8_t q_c[32])
{
    int off = 0;
    int ret = 0;

    TRY {
        THROW_IF(out == NULL || out_len == NULL || q_c == NULL, -1);
        EXEC(ssh_wire_put_string(out, cap, &off, q_c, 32));
        *out_len = off;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "kex_ecdh_init_encode failed");
    }

    return ret;
}

int ssh_kex_ecdh_init_decode(const uint8_t *in, int in_len, uint8_t q_c[32])
{
    int off = 0, len = 0;
    int ret = 0;

    TRY {
        THROW_IF(in == NULL || q_c == NULL, -1);
        EXEC(__get_string(in, in_len, &off, q_c, 32, &len));
        THROW_IF(len != 32 || off != in_len, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "kex_ecdh_init_decode failed");
    }

    return ret;
}

int ssh_kex_ecdh_reply_encode(uint8_t *out, int cap, int *out_len,
                              const uint8_t *k_s, int k_s_len,
                              const uint8_t q_s[32],
                              const uint8_t *sig, int sig_len)
{
    int off = 0;
    int ret = 0;

    TRY {
        THROW_IF(out == NULL || out_len == NULL || k_s == NULL ||
                 q_s == NULL || sig == NULL, -1);
        EXEC(ssh_wire_put_string(out, cap, &off, k_s, k_s_len));
        EXEC(ssh_wire_put_string(out, cap, &off, q_s, 32));
        EXEC(ssh_wire_put_string(out, cap, &off, sig, sig_len));
        *out_len = off;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "kex_ecdh_reply_encode failed");
    }

    return ret;
}

int ssh_kex_ecdh_reply_decode(const uint8_t *in, int in_len,
                              uint8_t *k_s, int k_s_cap, int *k_s_len,
                              uint8_t q_s[32],
                              uint8_t *sig, int sig_cap, int *sig_len)
{
    int off = 0, len = 0;
    int ret = 0;

    TRY {
        THROW_IF(in == NULL || k_s == NULL || q_s == NULL || sig == NULL, -1);
        THROW_IF(k_s_len == NULL || sig_len == NULL, -1);

        EXEC(__get_string(in, in_len, &off, k_s, k_s_cap, k_s_len));
        EXEC(__get_string(in, in_len, &off, q_s, 32, &len));
        THROW_IF(len != 32, -1);
        EXEC(__get_string(in, in_len, &off, sig, sig_cap, sig_len));
        THROW_IF(off != in_len, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "kex_ecdh_reply_decode failed");
    }

    return ret;
}

/**
 * @file kex.c
 * @Synopsis  SSH KEX 报文层：KEXINIT 编解码、算法协商、KEX_ECDH payload
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_kex.h>
#include <libobject/net/ssh/ssh_algo.h>
#include <libobject/net/ssh/ssh_wire.h>

#define KEXINIT_LIST_NUM 10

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
            EXEC(ssh_wire_put_cstring(out, out_cap, &off, lists[i]));
        }

        if (off + 5 > out_cap) {
            THROW(-1);
        }
        out[off++] = init->first_kex_packet_follows ? 1 : 0;
        EXEC(ssh_wire_put_u32(out, out_cap, &off, init->reserved));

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
            EXEC(ssh_wire_get_cstring(in, in_len, &off, lists[i], sizes[i]));
        }

        THROW_IF(off + 5 > in_len, -1);
        init->first_kex_packet_follows = in[off++];
        EXEC(ssh_wire_get_u32(in, in_len, &off, &init->reserved));

        THROW_IF(off != in_len, -1);           /* 必须恰好消费完 */
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kexinit_decode failed");
    }

    return ret;
}

#define SSH_KEX_NEGOTIATE_CHOOSE(field)                                      \
    do {                                                                     \
        if (ssh_algo_choose(client->field, server->field,                    \
                            out->field, sizeof(out->field)) != 1) {          \
            dbg_str(DBG_ERROR, "ssh kex negotiate failed at %s", #field);    \
            THROW(-1);                                                       \
        }                                                                    \
    } while (0)

int ssh_kex_negotiate(const ssh_kexinit_t *client, const ssh_kexinit_t *server,
                      ssh_kex_negotiated_t *out)
{
    int ret = 0;

    TRY {
        THROW_IF(client == NULL || server == NULL || out == NULL, -1);
        memset(out, 0, sizeof(*out));

        SSH_KEX_NEGOTIATE_CHOOSE(kex);
        SSH_KEX_NEGOTIATE_CHOOSE(hostkey);
        SSH_KEX_NEGOTIATE_CHOOSE(enc_c2s);
        SSH_KEX_NEGOTIATE_CHOOSE(enc_s2c);
        SSH_KEX_NEGOTIATE_CHOOSE(mac_c2s);
        SSH_KEX_NEGOTIATE_CHOOSE(mac_s2c);
        SSH_KEX_NEGOTIATE_CHOOSE(comp_c2s);
        SSH_KEX_NEGOTIATE_CHOOSE(comp_s2c);
    } CATCH (ret) {
    }

    return ret;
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
    const uint8_t *s = NULL;
    int off = 0, s_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(in == NULL || q_c == NULL, -1);
        EXEC(ssh_wire_get_string(in, in_len, &off, &s, &s_len));
        THROW_IF(s_len != 32, -1);
        memcpy(q_c, s, 32);
        THROW_IF(off != in_len, -1);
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
    const uint8_t *s = NULL;
    int off = 0, s_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(in == NULL || k_s == NULL || q_s == NULL || sig == NULL, -1);
        THROW_IF(k_s_len == NULL || sig_len == NULL, -1);

        EXEC(ssh_wire_get_string(in, in_len, &off, &s, &s_len));
        THROW_IF(s_len > k_s_cap, -1);
        memcpy(k_s, s, (size_t)s_len);
        *k_s_len = s_len;

        EXEC(ssh_wire_get_string(in, in_len, &off, &s, &s_len));
        THROW_IF(s_len != 32, -1);
        memcpy(q_s, s, 32);

        EXEC(ssh_wire_get_string(in, in_len, &off, &s, &s_len));
        THROW_IF(s_len > sig_cap, -1);
        memcpy(sig, s, (size_t)s_len);
        *sig_len = s_len;

        THROW_IF(off != in_len, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "kex_ecdh_reply_decode failed");
    }

    return ret;
}

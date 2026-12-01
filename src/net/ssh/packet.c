/**
 * @file packet.c
 * @Synopsis  SSH 二进制报文编解码（RFC 4253 §6，加密前）
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_packet.h>
#include <libobject/core/utils/random/rng.h>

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

int ssh_packet_encode_ex(uint8_t *out, int out_cap, int *out_len,
                         uint8_t msg_type, const uint8_t *body, int body_len,
                         int block_size)
{
    int payload_len, pad, packet_len, total;
    int ret = 0;

    TRY {
        THROW_IF(out == NULL || out_len == NULL, -1);
        THROW_IF(body == NULL && body_len > 0, -1);
        THROW_IF(body_len < 0, -1);
        THROW_IF(block_size < SSH_PACKET_BLOCK || block_size > 32, -1);

        payload_len = 1 + body_len;              /* msg_type + body */
        pad = block_size - ((5 + payload_len) % block_size);
        if (pad < 4) {
            pad += block_size;
        }
        /* packet_length 覆盖 padding_length + payload + padding */
        packet_len = 1 + payload_len + pad;
        total = 4 + packet_len;
        THROW_IF(total > out_cap || total > SSH_PACKET_MAX, -1);
        THROW_IF((total % block_size) != 0, -1);

        __put_u32(out, (uint32_t)packet_len);
        out[4] = (uint8_t)pad;
        out[5] = msg_type;
        if (body_len > 0) {
            memcpy(out + 6, body, (size_t)body_len);
        }
        if (rng_bytes(out + 5 + payload_len, pad) < 0) {
            memset(out + 5 + payload_len, 0, (size_t)pad);
        }

        *out_len = total;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_packet_encode failed, body_len:%d", body_len);
    }

    return ret;
}

int ssh_packet_encode(uint8_t *out, int out_cap, int *out_len,
                      uint8_t msg_type, const uint8_t *body, int body_len)
{
    return ssh_packet_encode_ex(out, out_cap, out_len, msg_type,
                                body, body_len, SSH_PACKET_BLOCK);
}

int ssh_packet_decode(const uint8_t *in, int in_len, int *consumed,
                      uint8_t *msg_type, uint8_t *body, int body_cap,
                      int *body_len)
{
    uint32_t packet_len;
    int pad, payload_len;
    int ret = 0;

    TRY {
        THROW_IF(in == NULL || consumed == NULL || msg_type == NULL ||
                 body_len == NULL, -1);
        THROW_IF(body == NULL && body_cap > 0, -1);
        THROW_IF(in_len < 4, -1);

        packet_len = __get_u32(in);
        THROW_IF(packet_len < 6 || packet_len > SSH_PACKET_MAX - 4, -1);
        THROW_IF(in_len < (int)packet_len + 4, -1);

        pad = in[4];
        THROW_IF(pad < 4 || (uint32_t)pad >= packet_len, -1);

        payload_len = (int)packet_len - pad - 1;
        THROW_IF(payload_len < 1, -1);
        THROW_IF(payload_len - 1 > body_cap, -1);

        *msg_type = in[5];
        if (payload_len > 1) {
            memcpy(body, in + 6, (size_t)(payload_len - 1));
        }
        *body_len = payload_len - 1;
        *consumed = 4 + (int)packet_len;
    } CATCH (ret) {
        dbg_str(DBG_DETAIL, "ssh_packet_decode failed, in_len:%d", in_len);
    }

    return ret;
}

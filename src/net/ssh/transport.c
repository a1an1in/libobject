/**
 * @file transport.c
 * @Synopsis  SSH 传输层基础：banner 交换与明文报文收发
 */
#include <stdlib.h>
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_transport.h>
#include <libobject/net/ssh/ssh_banner.h>
#include <libobject/net/ssh/ssh_packet.h>

static int __write_all(ssh_transport_t *t, const uint8_t *buf, int len)
{
    int off = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || t->write == NULL, -1);
        THROW_IF(buf == NULL && len > 0, -1);

        while (off < len) {
            int n = t->write(t->io_ctx, buf + off, len - off);

            THROW_IF(n <= 0, -1);
            off += n;
        }
    } CATCH (ret) {
    }

    return ret;
}

static int __read_all(ssh_transport_t *t, uint8_t *buf, int len)
{
    int off = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || t->read == NULL, -1);
        THROW_IF(buf == NULL && len > 0, -1);

        while (off < len) {
            int n = t->read(t->io_ctx, buf + off, len - off);

            THROW_IF(n <= 0, -1);
            off += n;
        }
    } CATCH (ret) {
    }

    return ret;
}

int ssh_transport_init(ssh_transport_t *t,
                       ssh_transport_write_fn write,
                       ssh_transport_read_fn read,
                       void *io_ctx,
                       const char *software,
                       ssh_transport_hostkey_fn hostkey_check)
{
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || write == NULL || read == NULL, -1);

        memset(t, 0, sizeof(*t));
        t->write = write;
        t->read = read;
        t->io_ctx = io_ctx;
        t->hostkey_check = hostkey_check;
        strncpy(t->software, software == NULL ? "libobject" : software,
                sizeof(t->software) - 1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_transport_init failed");
    }

    return ret;
}

int ssh_transport_exchange_banner(ssh_transport_t *t)
{
    uint8_t acc[SSH_TRANSPORT_VERSION_MAX];
    char line[SSH_TRANSPORT_VERSION_MAX];
    int acc_len = 0, n, consumed = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL, -1);

        n = ssh_banner_format(line, sizeof(line), t->software);
        THROW_IF(n < 0, -1);

        /* v_c 不含结尾 CRLF，供 exchange hash 使用 */
        THROW_IF(n < 2 || n - 2 >= (int)sizeof(t->v_c), -1);
        memcpy(t->v_c, line, (size_t)(n - 2));
        t->v_c[n - 2] = '\0';

        EXEC(__write_all(t, (const uint8_t *)line, n));

        /* 逐字节读取，直到出现合法版本行（允许服务端前置注释行） */
        while (acc_len < (int)sizeof(acc)) {
            EXEC(__read_all(t, acc + acc_len, 1));
            acc_len++;

            n = ssh_banner_parse(acc, acc_len, t->v_s, sizeof(t->v_s),
                                 &consumed);
            THROW_IF(n < 0, -1);
            if (n > 0) {
                break;
            }
        }

        THROW_IF(n <= 0, -1);
        dbg_str(DBG_DETAIL, "ssh banner: client '%s', server '%s'",
                t->v_c, t->v_s);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_transport_exchange_banner failed");
    }

    return ret;
}

int ssh_transport_send_packet(ssh_transport_t *t, uint8_t msg_type,
                              const uint8_t *body, int body_len)
{
    uint8_t *pkt = NULL;
    int pkt_len = 0, cap;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || (body == NULL && body_len > 0), -1);
        THROW_IF(body_len < 0, -1);

        /* 4 字节长度 + padding_length + msg_type + body + 最多 2*block 的 padding */
        cap = 4 + 2 + body_len + 2 * SSH_PACKET_BLOCK;
        pkt = malloc((size_t)cap);
        THROW_IF(pkt == NULL, -1);

        EXEC(ssh_packet_encode(pkt, cap, &pkt_len, msg_type, body, body_len));
        EXEC(__write_all(t, pkt, pkt_len));

        t->seq_out++;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_transport_send_packet failed, type:%d",
                msg_type);
    }

    free(pkt);

    return ret;
}

int ssh_transport_recv_packet(ssh_transport_t *t, uint8_t *msg_type,
                              uint8_t *body, int body_cap, int *body_len)
{
    uint8_t hdr[4];
    uint8_t *pkt = NULL;
    uint32_t packet_len;
    int total, consumed = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || msg_type == NULL || body_len == NULL, -1);
        THROW_IF(body == NULL && body_cap > 0, -1);

        EXEC(__read_all(t, hdr, 4));
        packet_len = ((uint32_t)hdr[0] << 24) | ((uint32_t)hdr[1] << 16) |
                     ((uint32_t)hdr[2] << 8) | (uint32_t)hdr[3];
        THROW_IF(packet_len < 6 || packet_len > SSH_PACKET_MAX - 4, -1);

        total = 4 + (int)packet_len;
        pkt = malloc((size_t)total);
        THROW_IF(pkt == NULL, -1);
        memcpy(pkt, hdr, 4);

        EXEC(__read_all(t, pkt + 4, total - 4));
        EXEC(ssh_packet_decode(pkt, total, &consumed, msg_type,
                               body, body_cap, body_len));
        THROW_IF(consumed != total, -1);

        t->seq_in++;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_transport_recv_packet failed");
    }

    free(pkt);

    return ret;
}

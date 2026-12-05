/**
 * @file transport.c
 * @Synopsis  SSH 传输层：banner、明文/加密报文收发（AES-CTR + HMAC-SHA256）
 */
#include <stdlib.h>
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_transport.h>
#include <libobject/net/ssh/ssh_banner.h>
#include <libobject/net/ssh/ssh_packet.h>
#include <libobject/net/ssh/ssh_wire.h>
#include <libobject/encoding/Hmac.h>
#include <libobject/crypto/Skcipher.h>

static int ssh_transport_ct_memcmp(const uint8_t *a, const uint8_t *b, int len)
{
    uint8_t diff = 0;
    int i;

    for (i = 0; i < len; i++) {
        diff |= (uint8_t)(a[i] ^ b[i]);
    }

    return diff == 0 ? 0 : -1;
}

static int ssh_transport_write_all(ssh_transport_t *t, const uint8_t *buf, int len)
{
    int off = 0;
    int n = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || t->write == NULL, -1);
        THROW_IF(buf == NULL && len > 0, -1);

        while (off < len) {
            n = t->write(t->io_ctx, buf + off, len - off);

            THROW_IF(n <= 0, -1);
            off += n;
        }
    } CATCH (ret) {
    }

    return ret;
}

static int ssh_transport_read_all(ssh_transport_t *t, uint8_t *buf, int len)
{
    int off = 0;
    int n = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || t->read == NULL, -1);
        THROW_IF(buf == NULL && len > 0, -1);

        while (off < len) {
            n = t->read(t->io_ctx, buf + off, len - off);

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
        t->role = SSH_TRANSPORT_CLIENT;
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

        EXEC(ssh_transport_write_all(t, (const uint8_t *)line, n));

        /* 逐字节读取，直到出现合法版本行（允许服务端前置注释行） */
        while (acc_len < (int)sizeof(acc)) {
            EXEC(ssh_transport_read_all(t, acc + acc_len, 1));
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

static Skcipher *ssh_transport_cipher_new(const uint8_t *key, int key_len,
                              const uint8_t *iv, int iv_len)
{
    allocator_t *allocator = allocator_get_default_instance();
    Skcipher *c = NULL;
    int ret = 0;

    TRY {
        THROW_IF(key == NULL || iv == NULL || key_len <= 0 || iv_len <= 0, -1);

        c = object_new(allocator, "Skcipher", NULL);
        THROW_IF(c == NULL, -1);

        EXEC(c->set_algo(c, "Ctr(Aes)"));
        EXEC(c->set_key(c, (char *)key, (void *)(size_t)key_len));
        EXEC(c->set_iv(c, (void *)iv));
    } CATCH (ret) {
        object_destroy(c);
        c = NULL;
    }

    return c;
}

int ssh_transport_activate_keys(ssh_transport_t *t)
{
    Skcipher *out = NULL, *in = NULL;
    const uint8_t *send_key, *send_iv, *recv_key, *recv_iv;
    int send_key_len, send_iv_len, recv_key_len, recv_iv_len;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL, -1);

        if (t->role == SSH_TRANSPORT_SERVER) {
            send_key = t->key_s2c;
            send_key_len = t->key_s2c_len;
            send_iv = t->iv_s2c;
            send_iv_len = t->iv_s2c_len;
            recv_key = t->key_c2s;
            recv_key_len = t->key_c2s_len;
            recv_iv = t->iv_c2s;
            recv_iv_len = t->iv_c2s_len;
        } else {
            send_key = t->key_c2s;
            send_key_len = t->key_c2s_len;
            send_iv = t->iv_c2s;
            send_iv_len = t->iv_c2s_len;
            recv_key = t->key_s2c;
            recv_key_len = t->key_s2c_len;
            recv_iv = t->iv_s2c;
            recv_iv_len = t->iv_s2c_len;
        }

        out = ssh_transport_cipher_new(send_key, send_key_len, send_iv, send_iv_len);
        THROW_IF(out == NULL, -1);
        in = ssh_transport_cipher_new(recv_key, recv_key_len, recv_iv, recv_iv_len);
        THROW_IF(in == NULL, -1);

        object_destroy(t->cipher_out);
        object_destroy(t->cipher_in);
        t->cipher_out = out;
        t->cipher_in = in;
        out = NULL;
        in = NULL;
    } CATCH (ret) {
        object_destroy(out);
        object_destroy(in);
        dbg_str(DBG_ERROR, "ssh_transport_activate_keys failed");
    }

    return ret;
}

void ssh_transport_deinit(ssh_transport_t *t)
{
    if (t == NULL) {
        return;
    }

    object_destroy(t->cipher_out);
    object_destroy(t->cipher_in);
    t->cipher_out = NULL;
    t->cipher_in = NULL;
    t->keys_ready = 0;
}

static int ssh_transport_send_plain(ssh_transport_t *t, uint8_t msg_type,
                        const uint8_t *body, int body_len)
{
    uint8_t *pkt = NULL;
    int pkt_len = 0, cap;
    int ret = 0;

    TRY {
        /* 4 字节长度 + padding_length + msg_type + body + 最多 2*block 的 padding */
        cap = 4 + 2 + body_len + 2 * SSH_PACKET_BLOCK;
        pkt = malloc((size_t)cap);
        THROW_IF(pkt == NULL, -1);

        EXEC(ssh_packet_encode(pkt, cap, &pkt_len, msg_type, body, body_len));
        EXEC(ssh_transport_write_all(t, pkt, pkt_len));

        t->seq_out++;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_transport_send_packet failed, type:%d",
                msg_type);
    }

    free(pkt);

    return ret;
}

static int ssh_transport_send_encrypted(ssh_transport_t *t, uint8_t msg_type,
                            const uint8_t *body, int body_len)
{
    Skcipher *cipher = (Skcipher *)t->cipher_out;
    const uint8_t *mac_key;
    int mac_key_len, block_size, cap, pkt_len = 0;
    uint8_t *pkt = NULL, *mac_in = NULL, *wire = NULL;
    uint8_t mac[SSH_TRANSPORT_MAC_MAX];
    u32 enc_len;
    int seq_off = 0;
    int ret = 0;

    TRY {
        THROW_IF(cipher == NULL, -1);

        if (t->role == SSH_TRANSPORT_SERVER) {
            mac_key = t->mac_s2c;
            mac_key_len = t->mac_s2c_len;
            block_size = t->block_size_s2c;
        } else {
            mac_key = t->mac_c2s;
            mac_key_len = t->mac_c2s_len;
            block_size = t->block_size_c2s;
        }
        THROW_IF(mac_key_len != 32 || block_size < 8, -1);

        cap = 4 + 2 + body_len + 2 * block_size;
        pkt = malloc((size_t)cap);
        THROW_IF(pkt == NULL, -1);

        EXEC(ssh_packet_encode_ex(pkt, cap, &pkt_len, msg_type,
                                  body, body_len, block_size));

        /* MAC = HMAC(key, seq || plaintext_packet) */
        mac_in = malloc((size_t)(4 + pkt_len));
        THROW_IF(mac_in == NULL, -1);
        {
            EXEC(ssh_wire_put_u32(mac_in, 4, &seq_off, t->seq_out));
        }
        memcpy(mac_in + 4, pkt, (size_t)pkt_len);
        EXEC(hmac_sha256(mac_key, mac_key_len, mac_in, 4 + pkt_len, mac));

        wire = malloc((size_t)(pkt_len + mac_key_len));
        THROW_IF(wire == NULL, -1);
        enc_len = (u32)pkt_len;
        EXEC(cipher->encrypt(cipher, pkt, (u32)pkt_len, wire, &enc_len));
        THROW_IF((int)enc_len != pkt_len, -1);
        memcpy(wire + pkt_len, mac, (size_t)mac_key_len);

        EXEC(ssh_transport_write_all(t, wire, pkt_len + mac_key_len));
        t->seq_out++;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_transport_send_encrypted failed, type:%d",
                msg_type);
    }

    free(pkt);
    free(mac_in);
    free(wire);

    return ret;
}

int ssh_transport_send_packet(ssh_transport_t *t, uint8_t msg_type,
                              const uint8_t *body, int body_len)
{
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || (body == NULL && body_len > 0), -1);
        THROW_IF(body_len < 0, -1);

        if (t->keys_ready) {
            THROW_IF(t->cipher_out == NULL, -1);
            EXEC(ssh_transport_send_encrypted(t, msg_type, body, body_len));
        } else {
            EXEC(ssh_transport_send_plain(t, msg_type, body, body_len));
        }
    } CATCH (ret) {
    }

    return ret;
}

static int ssh_transport_recv_plain(ssh_transport_t *t, uint8_t *msg_type,
                        uint8_t *body, int body_cap, int *body_len)
{
    uint8_t hdr[4];
    uint8_t *pkt = NULL;
    uint32_t packet_len;
    int total, consumed = 0;
    int hdr_off = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_transport_read_all(t, hdr, 4));
        EXEC(ssh_wire_get_u32(hdr, 4, &hdr_off, &packet_len));
        THROW_IF(packet_len < 6 || packet_len > SSH_PACKET_MAX - 4, -1);

        total = 4 + (int)packet_len;
        pkt = malloc((size_t)total);
        THROW_IF(pkt == NULL, -1);
        memcpy(pkt, hdr, 4);

        EXEC(ssh_transport_read_all(t, pkt + 4, total - 4));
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

static int ssh_transport_recv_encrypted(ssh_transport_t *t, uint8_t *msg_type,
                            uint8_t *body, int body_cap, int *body_len)
{
    Skcipher *cipher = (Skcipher *)t->cipher_in;
    const uint8_t *mac_key;
    int mac_key_len, block_size;
    uint8_t *pkt = NULL, *mac = NULL, *mac_in = NULL;
    uint8_t expect[SSH_TRANSPORT_MAC_MAX];
    uint32_t packet_len;
    int total, remain, consumed = 0;
    int hdr_off = 0;
    int seq_off = 0;
    u32 n;
    int ret = 0;

    TRY {
        THROW_IF(cipher == NULL, -1);

        if (t->role == SSH_TRANSPORT_SERVER) {
            mac_key = t->mac_c2s;
            mac_key_len = t->mac_c2s_len;
            block_size = t->block_size_c2s;
        } else {
            mac_key = t->mac_s2c;
            mac_key_len = t->mac_s2c_len;
            block_size = t->block_size_s2c;
        }
        THROW_IF(mac_key_len != 32 || block_size < 8, -1);

        pkt = malloc((size_t)SSH_PACKET_MAX);
        THROW_IF(pkt == NULL, -1);

        /* 先解密第一个块，取出 packet_length，再解密剩余部分 */
        EXEC(ssh_transport_read_all(t, pkt, block_size));
        n = (u32)block_size;
        EXEC(cipher->decrypt(cipher, pkt, (u32)block_size, pkt, &n));
        THROW_IF((int)n != block_size, -1);

        EXEC(ssh_wire_get_u32(pkt, block_size, &hdr_off, &packet_len));
        THROW_IF(packet_len < 6 || packet_len > SSH_PACKET_MAX - 4, -1);

        total = 4 + (int)packet_len;
        THROW_IF(total > SSH_PACKET_MAX || (total % block_size) != 0, -1);

        remain = total - block_size;
        if (remain > 0) {
            EXEC(ssh_transport_read_all(t, pkt + block_size, remain));
            n = (u32)remain;
            EXEC(cipher->decrypt(cipher, pkt + block_size, (u32)remain,
                                 pkt + block_size, &n));
            THROW_IF((int)n != remain, -1);
        }

        mac = malloc((size_t)mac_key_len);
        THROW_IF(mac == NULL, -1);
        EXEC(ssh_transport_read_all(t, mac, mac_key_len));

        mac_in = malloc((size_t)(4 + total));
        THROW_IF(mac_in == NULL, -1);
        {
            EXEC(ssh_wire_put_u32(mac_in, 4, &seq_off, t->seq_in));
        }
        memcpy(mac_in + 4, pkt, (size_t)total);
        EXEC(hmac_sha256(mac_key, mac_key_len, mac_in, 4 + total, expect));
        THROW_IF(ssh_transport_ct_memcmp(expect, mac, mac_key_len) != 0, -1);

        EXEC(ssh_packet_decode(pkt, total, &consumed, msg_type,
                               body, body_cap, body_len));
        THROW_IF(consumed != total, -1);

        t->seq_in++;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_transport_recv_encrypted failed");
    }

    free(pkt);
    free(mac);
    free(mac_in);

    return ret;
}

int ssh_transport_recv_packet(ssh_transport_t *t, uint8_t *msg_type,
                              uint8_t *body, int body_cap, int *body_len)
{
    int ret = 0;

    TRY {
        THROW_IF(t == NULL || msg_type == NULL || body_len == NULL, -1);
        THROW_IF(body == NULL && body_cap > 0, -1);

        if (t->keys_ready) {
            THROW_IF(t->cipher_in == NULL, -1);
            EXEC(ssh_transport_recv_encrypted(t, msg_type, body, body_cap, body_len));
        } else {
            EXEC(ssh_transport_recv_plain(t, msg_type, body, body_cap, body_len));
        }
    } CATCH (ret) {
    }

    return ret;
}

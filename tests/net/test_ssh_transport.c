/**
 * @file test_ssh_transport.c
 * @Synopsis  SSH 传输层握手端到端测试（内存 fake server）
 *
 * 客户端走 ssh_transport_exchange_banner + ssh_kex_session_run；
 * 服务端在写回调里按脚本响应：banner / KEXINIT / ECDH_REPLY+NEWKEYS。
 */
#include <string.h>
#include <stdlib.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_transport.h>
#include <libobject/net/ssh/ssh_kex_session.h>
#include <libobject/net/ssh/ssh_banner.h>
#include <libobject/net/ssh/ssh_packet.h>
#include <libobject/net/ssh/ssh_wire.h>
#include <libobject/net/ssh/ssh_kex_crypto.h>
#include <libobject/net/ssh/ssh_kex.h>
#include <libobject/crypto/Sign.h>
#include <libobject/encoding/hex.h>
#include "../test_log.h"

#define FS_BUF 16384
#define FS_SERVER_VERSION "SSH-2.0-OpenSSH_9.6"

typedef struct fake_server_s {
    uint8_t in[FS_BUF];
    int in_len, in_pos;
    uint8_t out[FS_BUF];
    int out_len, out_pos;

    int state;                          /* 0=banner 1=kexinit 2=ecdh 3=newkeys 4=done */
    char v_s[SSH_TRANSPORT_VERSION_MAX];
    char v_c[SSH_TRANSPORT_VERSION_MAX];

    ssh_kexinit_t client_kexinit;
    ssh_kexinit_t server_kexinit;
    uint8_t i_c[SSH_TRANSPORT_KEX_BLOB_MAX];
    int i_c_len;
    uint8_t i_s[SSH_TRANSPORT_KEX_BLOB_MAX];
    int i_s_len;

    uint8_t seed[32], pub[32];
    uint8_t priv[32], q_c[32], q_s[32];
    uint8_t k_mpint[64];
    int k_mpint_len;
    uint8_t h[32];

    uint8_t k_s[SSH_TRANSPORT_HOSTKEY_MAX];
    int k_s_len;

    int tamper_sig;
    int failed;
} fake_server_t;

static uint32_t fake_server_get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int fake_server_out_add(fake_server_t *s, const uint8_t *buf, int len)
{
    if (s->out_len + len > FS_BUF) {
        return -1;
    }
    memcpy(s->out + s->out_len, buf, (size_t)len);
    s->out_len += len;

    return 1;
}

static int fake_server_send_packet(fake_server_t *s, uint8_t msg_type,
                            const uint8_t *body, int body_len)
{
    uint8_t pkt[4096];
    int pkt_len = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_packet_encode(pkt, sizeof(pkt), &pkt_len,
                               msg_type, body, body_len));
        EXEC(fake_server_out_add(s, pkt, pkt_len));
    } CATCH (ret) {
        s->failed = 1;
    }

    return ret;
}

static int fake_server_take_packet(fake_server_t *s, uint8_t *msg_type,
                            uint8_t *body, int body_cap, int *body_len)
{
    uint32_t packet_len;
    int consumed = 0;

    if (s->in_len - s->in_pos < 4) {
        return 0;
    }
    packet_len = fake_server_get_u32(s->in + s->in_pos);
    if (packet_len < 6 || packet_len > SSH_PACKET_MAX - 4) {
        s->failed = 1;
        return -1;
    }
    if (s->in_len - s->in_pos < 4 + (int)packet_len) {
        return 0;
    }
    if (ssh_packet_decode(s->in + s->in_pos, s->in_len - s->in_pos,
                          &consumed, msg_type, body, body_cap,
                          body_len) < 0) {
        s->failed = 1;
        return -1;
    }
    s->in_pos += consumed;

    return 1;
}

static int fake_server_fill_kexinit(fake_server_t *s)
{
    ssh_kexinit_t *k = &s->server_kexinit;

    memset(k, 0, sizeof(*k));
    memset(k->cookie, 0x5a, sizeof(k->cookie));
    strcpy(k->kex, "curve25519-sha256");
    strcpy(k->hostkey, "rsa-sha2-256,ssh-ed25519");
    strcpy(k->enc_c2s, "aes256-ctr,aes128-ctr");
    strcpy(k->enc_s2c, "aes256-ctr,aes128-ctr");
    strcpy(k->mac_c2s, "hmac-sha2-256");
    strcpy(k->mac_s2c, "hmac-sha2-256");
    strcpy(k->comp_c2s, "none");
    strcpy(k->comp_s2c, "none");

    return 1;
}

static int fake_server_build_hostkey(fake_server_t *s)
{
    int off = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_wire_put_cstring(s->k_s, sizeof(s->k_s), &off,
                                  "ssh-ed25519"));
        EXEC(ssh_wire_put_string(s->k_s, sizeof(s->k_s), &off,
                                 s->pub, sizeof(s->pub)));
        s->k_s_len = off;
    } CATCH (ret) {
        s->failed = 1;
    }

    return ret;
}

static int fake_server_sign_h(fake_server_t *s, uint8_t *sig, int *sig_len)
{
    allocator_t *allocator = allocator_get_default_instance();
    uint8_t priv[64];
    sign_key_t key;
    Sign *sign = NULL;
    int ret = 0;

    TRY {
        memcpy(priv, s->seed, 32);
        memcpy(priv + 32, s->pub, 32);

        sign = object_new(allocator, "Sign", NULL);
        THROW_IF(sign == NULL, -1);
        EXEC(sign->set_alg(sign, "ed25519"));

        memset(&key, 0, sizeof(key));
        key.type = SIGN_KEY_ED25519_PRIVATE;
        key.priv = priv;
        key.priv_len = 64;

        *sig_len = 64;
        EXEC(sign->sign(sign, &key, s->h, sizeof(s->h), sig, sig_len));

        if (s->tamper_sig) {
            sig[0] ^= 0x01;
        }
    } CATCH (ret) {
        s->failed = 1;
    } FINALLY {
        object_destroy(sign);
    }

    return ret;
}

static int fake_server_do_kexinit(fake_server_t *s, const uint8_t *body, int body_len)
{
    uint8_t out_body[SSH_TRANSPORT_KEX_BLOB_MAX];
    int out_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(body_len + 1 > (int)sizeof(s->i_c), -1);
        s->i_c[0] = SSH_MSG_KEXINIT;
        memcpy(s->i_c + 1, body, (size_t)body_len);
        s->i_c_len = body_len + 1;

        EXEC(ssh_kexinit_decode(body, body_len, &s->client_kexinit));
        fake_server_fill_kexinit(s);

        EXEC(ssh_kexinit_encode(out_body, sizeof(out_body), &out_len,
                                &s->server_kexinit));
        THROW_IF(out_len + 1 > (int)sizeof(s->i_s), -1);
        s->i_s[0] = SSH_MSG_KEXINIT;
        memcpy(s->i_s + 1, out_body, (size_t)out_len);
        s->i_s_len = out_len + 1;

        EXEC(fake_server_send_packet(s, SSH_MSG_KEXINIT, out_body, out_len));
    } CATCH (ret) {
        s->failed = 1;
    }

    return ret;
}

static int fake_server_do_ecdh(fake_server_t *s, const uint8_t *body, int body_len)
{
    uint8_t sig_blob[512], sig[64];
    uint8_t reply[SSH_TRANSPORT_HOSTKEY_MAX + 512];
    int sig_blob_len = 0, sig_len = 0, reply_len = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_kex_ecdh_init_decode(body, body_len, s->q_c));

        EXEC(ssh_kex_crypto_curve25519_keypair(s->priv, s->q_s));
        EXEC(ssh_kex_crypto_curve25519_shared_mpint(s->priv, s->q_c,
                                         s->k_mpint, sizeof(s->k_mpint),
                                         &s->k_mpint_len));

        EXEC(fake_server_build_hostkey(s));
        EXEC(ssh_kex_crypto_hash_sha256(s->v_c, s->v_s,
                                 s->i_c, s->i_c_len,
                                 s->i_s, s->i_s_len,
                                 s->k_s, s->k_s_len,
                                 s->q_c, sizeof(s->q_c),
                                 s->q_s, sizeof(s->q_s),
                                 s->k_mpint, s->k_mpint_len, s->h));

        EXEC(fake_server_sign_h(s, sig, &sig_len));

        {
            int off = 0;

            EXEC(ssh_wire_put_cstring(sig_blob, sizeof(sig_blob), &off,
                                      "ssh-ed25519"));
            EXEC(ssh_wire_put_string(sig_blob, sizeof(sig_blob), &off,
                                     sig, sig_len));
            sig_blob_len = off;
        }

        EXEC(ssh_kex_ecdh_reply_encode(reply, sizeof(reply), &reply_len,
                                       s->k_s, s->k_s_len,
                                       s->q_s, sig_blob, sig_blob_len));
        EXEC(fake_server_send_packet(s, SSH_MSG_KEX_ECDH_REPLY, reply, reply_len));
        EXEC(fake_server_send_packet(s, SSH_MSG_NEWKEYS, NULL, 0));
    } CATCH (ret) {
        s->failed = 1;
    }

    return ret;
}

static int fake_server_pump(fake_server_t *s)
{
    uint8_t body[4096];
    uint8_t msg_type = 0;
    int body_len = 0, r;
    int n;

    for (;;) {
        if (s->state == 0) {
            int i;

            for (i = s->in_pos; i < s->in_len; i++) {
                if (s->in[i] == '\n') {
                    break;
                }
            }
            if (i >= s->in_len) {
                return 1;
            }
            n = i - s->in_pos;
            if (n > 0 && s->in[i - 1] == '\r') {
                n--;
            }
            if (n >= (int)sizeof(s->v_c)) {
                s->failed = 1;
                return -1;
            }
            memcpy(s->v_c, s->in + s->in_pos, (size_t)n);
            s->v_c[n] = '\0';
            s->in_pos = i + 1;
            s->state = 1;
            continue;
        }

        r = fake_server_take_packet(s, &msg_type, body, sizeof(body), &body_len);
        if (r <= 0) {
            return r;
        }

        if (s->state == 1) {
            if (msg_type != SSH_MSG_KEXINIT) {
                s->failed = 1;
                return -1;
            }
            if (fake_server_do_kexinit(s, body, body_len) < 0) {
                return -1;
            }
            s->state = 2;
        } else if (s->state == 2) {
            if (msg_type != SSH_MSG_KEX_ECDH_INIT) {
                s->failed = 1;
                return -1;
            }
            if (fake_server_do_ecdh(s, body, body_len) < 0) {
                return -1;
            }
            s->state = 3;
        } else if (s->state == 3) {
            if (msg_type != SSH_MSG_NEWKEYS || body_len != 0) {
                s->failed = 1;
                return -1;
            }
            s->state = 4;
            return 1;
        } else {
            return 1;
        }
    }
}

static int test_client_write(void *ctx, const uint8_t *buf, int len)
{
    fake_server_t *s = (fake_server_t *)ctx;

    if (s->in_len + len > FS_BUF) {
        return -1;
    }
    memcpy(s->in + s->in_len, buf, (size_t)len);
    s->in_len += len;

    if (fake_server_pump(s) < 0) {
        return -1;
    }

    return len;
}

static int test_client_read(void *ctx, uint8_t *buf, int len)
{
    fake_server_t *s = (fake_server_t *)ctx;

    if (s->out_len - s->out_pos < len) {
        return -1;
    }
    memcpy(buf, s->out + s->out_pos, (size_t)len);
    s->out_pos += len;

    return len;
}

static int fake_server_init(fake_server_t *s, int tamper_sig)
{
    char line[SSH_TRANSPORT_VERSION_MAX];
    int n;
    int ret = 0;

    TRY {
        memset(s, 0, sizeof(*s));
        s->tamper_sig = tamper_sig;

        THROW_IF(hex_decode(
            "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
            s->seed, sizeof(s->seed)) != 32, -1);
        THROW_IF(hex_decode(
            "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
            s->pub, sizeof(s->pub)) != 32, -1);

        n = ssh_banner_format(line, sizeof(line), "OpenSSH_9.6");
        THROW_IF(n < 0, -1);
        memcpy(s->v_s, line, (size_t)(n - 2));
        s->v_s[n - 2] = '\0';

        /* 故意加一行注释，验证客户端会跳过 */
        EXEC(fake_server_out_add(s, (const uint8_t *)"welcome to test\r\n",
                          (int)strlen("welcome to test\r\n")));
        EXEC(fake_server_out_add(s, (const uint8_t *)line, n));
    } CATCH (ret) {
    }

    return ret;
}

static int expect_same(const char *what, const uint8_t *a, int a_len,
                        const uint8_t *b, int b_len)
{
    if (a_len != b_len || memcmp(a, b, (size_t)a_len) != 0) {
        dbg_str(DBG_ERROR, "ssh transport: %s mismatch", what);
        return -1;
    }

    return 1;
}

static int expect_derived_keys(ssh_transport_t *t, fake_server_t *s)
{
    uint8_t out[32];
    int ret = 0;

    TRY {
        EXEC(ssh_kex_crypto_derive_sha256(s->k_mpint, s->k_mpint_len, s->h, 32, s->h,
                                   'A', out, t->iv_c2s_len));
        EXEC(expect_same("IV c2s", t->iv_c2s, t->iv_c2s_len, out, t->iv_c2s_len));
        EXEC(ssh_kex_crypto_derive_sha256(s->k_mpint, s->k_mpint_len, s->h, 32, s->h,
                                   'B', out, t->iv_s2c_len));
        EXEC(expect_same("IV s2c", t->iv_s2c, t->iv_s2c_len, out, t->iv_s2c_len));
        EXEC(ssh_kex_crypto_derive_sha256(s->k_mpint, s->k_mpint_len, s->h, 32, s->h,
                                   'C', out, t->key_c2s_len));
        EXEC(expect_same("key c2s", t->key_c2s, t->key_c2s_len, out, t->key_c2s_len));
        EXEC(ssh_kex_crypto_derive_sha256(s->k_mpint, s->k_mpint_len, s->h, 32, s->h,
                                   'D', out, t->key_s2c_len));
        EXEC(expect_same("key s2c", t->key_s2c, t->key_s2c_len, out, t->key_s2c_len));
        EXEC(ssh_kex_crypto_derive_sha256(s->k_mpint, s->k_mpint_len, s->h, 32, s->h,
                                   'E', out, t->mac_c2s_len));
        EXEC(expect_same("mac c2s", t->mac_c2s, t->mac_c2s_len, out, t->mac_c2s_len));
        EXEC(ssh_kex_crypto_derive_sha256(s->k_mpint, s->k_mpint_len, s->h, 32, s->h,
                                   'F', out, t->mac_s2c_len));
        EXEC(expect_same("mac s2c", t->mac_s2c, t->mac_s2c_len, out, t->mac_s2c_len));
    } CATCH (ret) {
    }

    return ret;
}

static int test_ssh_transport_handshake(TEST_ENTRY *entry, void *argc, void *argv)
{
    fake_server_t *s = NULL;
    ssh_transport_t t;
    int ret = 0;

    TRY {
        s = calloc(1, sizeof(*s));
        THROW_IF(s == NULL, -1);

        EXEC(fake_server_init(s, 0));
        EXEC(ssh_transport_init(&t, test_client_write, test_client_read, s,
                                "libobject", NULL));

        EXEC(ssh_transport_exchange_banner(&t));
        EXEC(ssh_kex_session_run(&t));

        THROW_IF(s->failed != 0, -1);
        THROW_IF(s->state != 4, -1);
        THROW_IF(t.keys_ready != 1, -1);

        THROW_IF(strcmp(t.v_s, FS_SERVER_VERSION) != 0, -1);
        THROW_IF(strcmp(t.negotiated.kex, "curve25519-sha256") != 0, -1);
        THROW_IF(strcmp(t.negotiated.hostkey, "ssh-ed25519") != 0, -1);
        THROW_IF(strcmp(t.negotiated.enc_c2s, "aes128-ctr") != 0, -1);
        THROW_IF(strcmp(t.negotiated.enc_s2c, "aes128-ctr") != 0, -1);
        THROW_IF(strcmp(t.negotiated.mac_c2s, "hmac-sha2-256") != 0, -1);
        THROW_IF(t.key_len_c2s != 16 || t.key_len_s2c != 16, -1);
        THROW_IF(t.block_size_c2s != 16 || t.block_size_s2c != 16, -1);

        THROW_IF(strcmp(t.hostkey_alg, "ssh-ed25519") != 0, -1);
        THROW_IF(t.k_s_len != s->k_s_len, -1);
        THROW_IF(memcmp(t.k_s, s->k_s, (size_t)s->k_s_len) != 0, -1);
        THROW_IF(memcmp(t.h, s->h, sizeof(s->h)) != 0, -1);
        THROW_IF(memcmp(t.session_id, s->h, sizeof(s->h)) != 0, -1);

        EXEC(expect_derived_keys(&t, s));

        ssh_transport_deinit(&t);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh transport handshake test failed");
    }

    free(s);

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_transport_handshake);

static int expect_hostkey_reject(void *ctx, const char *alg,
                            const uint8_t *blob, int blob_len,
                            const uint8_t *h, int h_len)
{
    (void)ctx;
    (void)alg;
    (void)blob;
    (void)blob_len;
    (void)h;
    (void)h_len;

    return 0;
}

static int test_ssh_transport_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    fake_server_t *s = NULL;
    ssh_transport_t t;
    int ret = 0;

    TRY {
        test_log_disable_errors();
        /* 1. 签名被篡改：协议验签必须失败 */
        s = calloc(1, sizeof(*s));
        THROW_IF(s == NULL, -1);
        EXEC(fake_server_init(s, 1));
        EXEC(ssh_transport_init(&t, test_client_write, test_client_read, s,
                                "libobject", NULL));
        EXEC(ssh_transport_exchange_banner(&t));
        THROW_IF(ssh_kex_session_run(&t) > 0, -1);
        free(s);
        s = NULL;

        /* 2. 信任回调拒绝主机密钥 */
        s = calloc(1, sizeof(*s));
        THROW_IF(s == NULL, -1);
        EXEC(fake_server_init(s, 0));
        EXEC(ssh_transport_init(&t, test_client_write, test_client_read, s,
                                "libobject", expect_hostkey_reject));
        EXEC(ssh_transport_exchange_banner(&t));
        THROW_IF(ssh_kex_session_run(&t) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh transport negative test failed");
    } FINALLY {
        test_log_enable_errors();
    }

    free(s);

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_transport_negative);

/* ------------------------------------------------------------------ *
 * 加密管线 loopback：握手后的 cipher 两端各持一份，验证加解密与 MAC
 * ------------------------------------------------------------------ */

typedef struct byte_buf_s {
    uint8_t data[8192];
    int len, pos;
} byte_buf_t;

typedef struct endpoint_s {
    byte_buf_t *tx;
    byte_buf_t *rx;
} endpoint_t;

static int bytebuf_put(byte_buf_t *b, const uint8_t *p, int len)
{
    if (b->len + len > (int)sizeof(b->data)) {
        return -1;
    }
    memcpy(b->data + b->len, p, (size_t)len);
    b->len += len;

    return len;
}

static int bytebuf_get(byte_buf_t *b, uint8_t *p, int len)
{
    if (b->len - b->pos < len) {
        return -1;
    }
    memcpy(p, b->data + b->pos, (size_t)len);
    b->pos += len;

    return len;
}

static int endpoint_write(void *ctx, const uint8_t *buf, int len)
{
    endpoint_t *ep = (endpoint_t *)ctx;

    return bytebuf_put(ep->tx, buf, len);
}

static int endpoint_read(void *ctx, uint8_t *buf, int len)
{
    endpoint_t *ep = (endpoint_t *)ctx;

    return bytebuf_get(ep->rx, buf, len);
}

static int test_ssh_transport_encrypted(TEST_ENTRY *entry, void *argc, void *argv)
{
    fake_server_t *s = NULL;
    ssh_transport_t client, peer;
    byte_buf_t c2s, s2c;
    endpoint_t client_ep, peer_ep;
    uint8_t body[256];
    uint8_t msg_type;
    int body_len;
    int i, ret = 0;

    TRY {
        test_log_disable_errors();
        s = calloc(1, sizeof(*s));
        THROW_IF(s == NULL, -1);
        EXEC(fake_server_init(s, 0));
        EXEC(ssh_transport_init(&client, test_client_write, test_client_read, s,
                                "libobject", NULL));
        EXEC(ssh_transport_exchange_banner(&client));
        EXEC(ssh_kex_session_run(&client));

        /* 复制一份 transport 作为服务端；两端各自创建 cipher */
        memcpy(&peer, &client, sizeof(peer));
        peer.role = SSH_TRANSPORT_SERVER;
        peer.cipher_out = NULL;
        peer.cipher_in = NULL;
        peer.seq_in = client.seq_out;      /* 客户端已发 3 个明文包 */
        peer.seq_out = client.seq_in;      /* 服务端已发 3 个明文包 */
        EXEC(ssh_transport_activate_keys(&peer));

        memset(&c2s, 0, sizeof(c2s));
        memset(&s2c, 0, sizeof(s2c));
        client_ep.tx = &c2s;
        client_ep.rx = &s2c;
        peer_ep.tx = &s2c;
        peer_ep.rx = &c2s;

        client.write = endpoint_write;
        client.read = endpoint_read;
        client.io_ctx = &client_ep;
        peer.write = endpoint_write;
        peer.read = endpoint_read;
        peer.io_ctx = &peer_ep;

        /* 客户端 -> 服务端（小包） */
        EXEC(ssh_transport_send_packet(&client, SSH_MSG_IGNORE,
                                       (const uint8_t *)"hello ssh", 9));
        EXEC(ssh_transport_recv_packet(&peer, &msg_type, body, sizeof(body),
                                       &body_len));
        THROW_IF(msg_type != SSH_MSG_IGNORE || body_len != 9, -1);
        THROW_IF(memcmp(body, "hello ssh", 9) != 0, -1);
        THROW_IF(client.seq_out != 4 || peer.seq_in != 4, -1);

        /* 服务端 -> 客户端（小包） */
        EXEC(ssh_transport_send_packet(&peer, SSH_MSG_DEBUG,
                                       (const uint8_t *)"pong", 4));
        EXEC(ssh_transport_recv_packet(&client, &msg_type, body, sizeof(body),
                                       &body_len));
        THROW_IF(msg_type != SSH_MSG_DEBUG || body_len != 4, -1);
        THROW_IF(memcmp(body, "pong", 4) != 0, -1);
        THROW_IF(peer.seq_out != 4 || client.seq_in != 4, -1);

        /* 双向各再发一个跨多块的包，验证 CTR 计数与序号连续 */
        for (i = 0; i < 100; i++) {
            body[i] = (uint8_t)i;
        }
        EXEC(ssh_transport_send_packet(&client, SSH_MSG_IGNORE,
                                       body, 100));
        EXEC(ssh_transport_recv_packet(&peer, &msg_type, body, sizeof(body),
                                       &body_len));
        THROW_IF(msg_type != SSH_MSG_IGNORE || body_len != 100, -1);
        for (i = 0; i < 100; i++) {
            THROW_IF(body[i] != (uint8_t)i, -1);
        }

        EXEC(ssh_transport_send_packet(&peer, SSH_MSG_DEBUG, body, 100));
        EXEC(ssh_transport_recv_packet(&client, &msg_type, body, sizeof(body),
                                       &body_len));
        THROW_IF(msg_type != SSH_MSG_DEBUG || body_len != 100, -1);

        /* MAC 被篡改：接收必须失败 */
        EXEC(ssh_transport_send_packet(&client, SSH_MSG_IGNORE,
                                       (const uint8_t *)"mac-test", 8));
        THROW_IF(c2s.len <= c2s.pos, -1);
        c2s.data[c2s.len - 1] ^= 0x01;
        THROW_IF(ssh_transport_recv_packet(&peer, &msg_type, body,
                                           sizeof(body), &body_len) > 0, -1);

        ssh_transport_deinit(&peer);
        ssh_transport_deinit(&client);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh transport encrypted test failed");
    } FINALLY {
        test_log_enable_errors();
    }

    free(s);

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_transport_encrypted);

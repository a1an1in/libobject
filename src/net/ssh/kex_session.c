/**
 * @file kex_session.c
 * @Synopsis  客户端 KEX 会话：KEXINIT / curve25519 / 验签 / NEWKEYS / 密钥派生
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_kex_session.h>
#include <libobject/net/ssh/ssh_kex_crypto.h>
#include <libobject/net/ssh/ssh_kex.h>
#include <libobject/net/ssh/ssh_hostkey.h>
#include <libobject/core/utils/random/rng.h>

static void ssh_kex_session_fill_client_kexinit(ssh_transport_t *t)
{
    ssh_kexinit_t *k = &t->client_kexinit;

    memset(k, 0, sizeof(*k));
    if (rng_bytes(k->cookie, sizeof(k->cookie)) < 0) {
        memset(k->cookie, 0, sizeof(k->cookie));
    }

    strcpy(k->kex, "curve25519-sha256");
    strcpy(k->hostkey, "ssh-ed25519,rsa-sha2-256,rsa-sha2-512");
    strcpy(k->enc_c2s, "aes128-ctr,aes256-ctr");
    strcpy(k->enc_s2c, "aes128-ctr,aes256-ctr");
    strcpy(k->mac_c2s, "hmac-sha2-256");
    strcpy(k->mac_s2c, "hmac-sha2-256");
    strcpy(k->comp_c2s, "none");
    strcpy(k->comp_s2c, "none");
    k->first_kex_packet_follows = 0;
}

static int ssh_kex_session_enc_params(const char *name, int *key_len, int *block_size)
{
    if (!strcmp(name, "aes128-ctr")) {
        *key_len = 16;
        *block_size = 16;
        return 1;
    }
    if (!strcmp(name, "aes256-ctr")) {
        *key_len = 32;
        *block_size = 16;
        return 1;
    }

    return -1;
}

static int ssh_kex_session_mac_params(const char *name, int *mac_len)
{
    if (!strcmp(name, "hmac-sha2-256")) {
        *mac_len = 32;
        return 1;
    }

    return -1;
}

static int ssh_kex_session_check_negotiated(ssh_transport_t *t)
{
    int ret = 0;

    TRY {
        THROW_IF(strcmp(t->negotiated.kex, "curve25519-sha256") != 0, -1);
        THROW_IF(strcmp(t->negotiated.comp_c2s, "none") != 0, -1);
        THROW_IF(strcmp(t->negotiated.comp_s2c, "none") != 0, -1);

        EXEC(ssh_kex_session_enc_params(t->negotiated.enc_c2s,
                          &t->key_len_c2s, &t->block_size_c2s));
        EXEC(ssh_kex_session_enc_params(t->negotiated.enc_s2c,
                          &t->key_len_s2c, &t->block_size_s2c));
        EXEC(ssh_kex_session_mac_params(t->negotiated.mac_c2s, &t->mac_len_c2s));
        EXEC(ssh_kex_session_mac_params(t->negotiated.mac_s2c, &t->mac_len_s2c));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh: unsupported negotiated algorithms");
    }

    return ret;
}

static int ssh_kex_session_send_kexinit(ssh_transport_t *t)
{
    uint8_t body[SSH_TRANSPORT_KEX_BLOB_MAX];
    int body_len = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_kexinit_encode(body, sizeof(body), &body_len,
                                &t->client_kexinit));
        THROW_IF(body_len + 1 > (int)sizeof(t->i_c), -1);

        t->i_c[0] = SSH_MSG_KEXINIT;
        memcpy(t->i_c + 1, body, (size_t)body_len);
        t->i_c_len = body_len + 1;

        EXEC(ssh_transport_send_packet(t, SSH_MSG_KEXINIT, body, body_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh kex send KEXINIT failed");
    }

    return ret;
}

static int ssh_kex_session_recv_kexinit(ssh_transport_t *t)
{
    uint8_t body[SSH_TRANSPORT_KEX_BLOB_MAX];
    uint8_t msg_type = 0;
    int body_len = 0;
    int ret = 0;

    TRY {
        EXEC(ssh_transport_recv_packet(t, &msg_type, body, sizeof(body),
                                       &body_len));
        THROW_IF(msg_type != SSH_MSG_KEXINIT, -1);
        THROW_IF(body_len + 1 > (int)sizeof(t->i_s), -1);

        t->i_s[0] = SSH_MSG_KEXINIT;
        memcpy(t->i_s + 1, body, (size_t)body_len);
        t->i_s_len = body_len + 1;

        EXEC(ssh_kexinit_decode(body, body_len, &t->server_kexinit));
        EXEC(ssh_kex_negotiate(&t->client_kexinit, &t->server_kexinit,
                               &t->negotiated));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh kex recv KEXINIT failed");
    }

    return ret;
}

static int ssh_kex_session_ecdh(ssh_transport_t *t,
                      uint8_t *k_mpint, int k_cap, int *k_mpint_len)
{
    uint8_t priv[32], q_c[32], q_s[32];
    uint8_t init_body[64];
    int init_len = 0;
    uint8_t reply_body[SSH_TRANSPORT_HOSTKEY_MAX + 512];
    uint8_t msg_type = 0;
    int reply_len = 0;
    uint8_t sig[SSH_TRANSPORT_HOSTKEY_MAX];
    int sig_len = 0;
    sign_key_t host_key;
    int ret = 0;

    TRY {
        THROW_IF(k_mpint == NULL || k_mpint_len == NULL, -1);
        EXEC(ssh_kex_crypto_curve25519_keypair(priv, q_c));

        EXEC(ssh_kex_ecdh_init_encode(init_body, sizeof(init_body),
                                      &init_len, q_c));
        EXEC(ssh_transport_send_packet(t, SSH_MSG_KEX_ECDH_INIT,
                                       init_body, init_len));

        EXEC(ssh_transport_recv_packet(t, &msg_type, reply_body,
                                       sizeof(reply_body), &reply_len));
        THROW_IF(msg_type != SSH_MSG_KEX_ECDH_REPLY, -1);

        EXEC(ssh_kex_ecdh_reply_decode(reply_body, reply_len,
                                       t->k_s, sizeof(t->k_s), &t->k_s_len,
                                       q_s, sig, sizeof(sig), &sig_len));

        EXEC(ssh_kex_crypto_curve25519_shared_mpint(priv, q_s,
                                         k_mpint, k_cap, k_mpint_len));

        EXEC(ssh_kex_crypto_hash_sha256(t->v_c, t->v_s,
                                 t->i_c, t->i_c_len,
                                 t->i_s, t->i_s_len,
                                 t->k_s, t->k_s_len,
                                 q_c, sizeof(q_c),
                                 q_s, sizeof(q_s),
                                 k_mpint, *k_mpint_len, t->h));

        memset(&host_key, 0, sizeof(host_key));
        EXEC(ssh_hostkey_decode(t->k_s, t->k_s_len, &host_key,
                                t->hostkey_alg, sizeof(t->hostkey_alg)));
        EXEC(ssh_hostkey_verify(t->k_s, t->k_s_len, sig, sig_len,
                                t->h, sizeof(t->h)));

        if (t->hostkey_check != NULL) {
            int ok = t->hostkey_check(t->io_ctx, t->hostkey_alg,
                                      t->k_s, t->k_s_len,
                                      t->h, sizeof(t->h));
            THROW_IF(ok != 1, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh kex ecdh/verify failed");
    }

    return ret;
}

static int ssh_kex_session_derive_keys(ssh_transport_t *t,
                         const uint8_t *k_mpint, int k_mpint_len)
{
    int ret = 0;

    TRY {
        THROW_IF(k_mpint == NULL || k_mpint_len <= 0, -1);
        THROW_IF(t->block_size_c2s <= 0 || t->block_size_s2c <= 0, -1);
        THROW_IF(t->key_len_c2s <= 0 || t->key_len_s2c <= 0, -1);
        THROW_IF(t->mac_len_c2s <= 0 || t->mac_len_s2c <= 0, -1);

        EXEC(ssh_kex_crypto_derive_sha256(k_mpint, k_mpint_len,
                                   t->h, sizeof(t->h), t->session_id, 'A',
                                   t->iv_c2s, t->block_size_c2s));
        t->iv_c2s_len = t->block_size_c2s;
        EXEC(ssh_kex_crypto_derive_sha256(k_mpint, k_mpint_len,
                                   t->h, sizeof(t->h), t->session_id, 'B',
                                   t->iv_s2c, t->block_size_s2c));
        t->iv_s2c_len = t->block_size_s2c;

        EXEC(ssh_kex_crypto_derive_sha256(k_mpint, k_mpint_len,
                                   t->h, sizeof(t->h), t->session_id, 'C',
                                   t->key_c2s, t->key_len_c2s));
        t->key_c2s_len = t->key_len_c2s;
        EXEC(ssh_kex_crypto_derive_sha256(k_mpint, k_mpint_len,
                                   t->h, sizeof(t->h), t->session_id, 'D',
                                   t->key_s2c, t->key_len_s2c));
        t->key_s2c_len = t->key_len_s2c;

        EXEC(ssh_kex_crypto_derive_sha256(k_mpint, k_mpint_len,
                                   t->h, sizeof(t->h), t->session_id, 'E',
                                   t->mac_c2s, t->mac_len_c2s));
        t->mac_c2s_len = t->mac_len_c2s;
        EXEC(ssh_kex_crypto_derive_sha256(k_mpint, k_mpint_len,
                                   t->h, sizeof(t->h), t->session_id, 'F',
                                   t->mac_s2c, t->mac_len_s2c));
        t->mac_s2c_len = t->mac_len_s2c;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh kex derive keys failed");
    }

    return ret;
}

int ssh_kex_session_run(ssh_transport_t *t)
{
    uint8_t k_mpint[64];
    int k_mpint_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(t == NULL, -1);

        ssh_kex_session_fill_client_kexinit(t);

        EXEC(ssh_kex_session_send_kexinit(t));
        EXEC(ssh_kex_session_recv_kexinit(t));
        EXEC(ssh_kex_session_check_negotiated(t));
        EXEC(ssh_kex_session_ecdh(t, k_mpint, sizeof(k_mpint), &k_mpint_len));

        /* 首次 KEX：session_id = H（rekey 时应保留原值） */
        memcpy(t->session_id, t->h, sizeof(t->session_id));
        EXEC(ssh_kex_session_derive_keys(t, k_mpint, k_mpint_len));

        EXEC(ssh_transport_send_packet(t, SSH_MSG_NEWKEYS, NULL, 0));
        {
            uint8_t body[16];
            uint8_t msg_type = 0;
            int body_len = 0;

            EXEC(ssh_transport_recv_packet(t, &msg_type, body, sizeof(body),
                                           &body_len));
            THROW_IF(msg_type != SSH_MSG_NEWKEYS || body_len != 0, -1);
        }

        t->keys_ready = 1;
        EXEC(ssh_transport_activate_keys(t));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh_kex_session_run failed");
    }

    return ret;
}

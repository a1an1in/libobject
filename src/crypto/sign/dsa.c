/**
 * @file dsa.c
 * @Synopsis  DSA 签名/验签（FIPS 186）
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/crypto/dsa.h>
#include <libobject/core/utils/bn/big_number.h>
#include <libobject/core/utils/bn/bn_limb.h>
#include <libobject/core/utils/random/rng.h>
#include <libobject/encoding/Digest_Sha1.h>
#include <libobject/encoding/Digest_Sha256.h>

#define DSA_MAX_BYTES (BN_LIMB_MAX_LIMBS * 4)

static int dsa_is_zero(const uint8_t *buf, int len)
{
    int i;

    for (i = 0; i < len; i++) {
        if (buf[i] != 0) {
            return 0;
        }
    }

    return 1;
}

static int dsa_hash(int hash_alg, const uint8_t *msg, int msg_len,
                    uint8_t *out, int *out_len)
{
    allocator_t *allocator = allocator_get_default_instance();
    Digest *digest = NULL;
    int ret = 0;

    TRY {
        THROW_IF(msg == NULL && msg_len > 0, -1);
        THROW_IF(out == NULL || out_len == NULL, -1);

        if (hash_alg == DSA_HASH_SHA1) {
            digest = object_new(allocator, "Digest_Sha1", NULL);
            *out_len = 20;
        } else if (hash_alg == DSA_HASH_SHA256) {
            digest = object_new(allocator, "Digest_Sha256", NULL);
            *out_len = 32;
        } else {
            THROW(-1);
        }
        THROW_IF(digest == NULL, -1);

        EXEC(digest->init(digest));
        if (msg_len > 0) {
            EXEC(digest->update(digest, msg, (unsigned int)msg_len));
        }
        EXEC(digest->final(digest, out, (unsigned int)*out_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "dsa hash failed, alg:%d", hash_alg);
    } FINALLY {
        object_destroy(digest);
    }

    return ret;
}

static int dsa_hash_z(int hash_alg, const uint8_t *msg, int msg_len,
                      const uint8_t *q, int q_len, uint8_t *z)
{
    uint8_t hash[64];
    int hash_len = 0, ret = 0;

    TRY {
        EXEC(dsa_hash(hash_alg, msg, msg_len, hash, &hash_len));
        THROW_IF(hash_len < q_len, -1);         /* DSA 取最左 q_len 字节 */
        memcpy(z, hash, (size_t)q_len);
    } CATCH (ret) {
    }

    return ret;
}

/* out = (a + b) mod m，参数均小于 m */
static int dsa_add_mod(uint8_t *out, int out_cap, int *out_len,
                       const uint8_t *a, int a_len,
                       const uint8_t *b, int b_len,
                       const uint8_t *m, int m_len)
{
    bn_limb_t al[BN_LIMB_MAX_LIMBS + 1];
    bn_limb_t bl[BN_LIMB_MAX_LIMBS + 1];
    bn_limb_t rl[BN_LIMB_MAX_LIMBS + 1];
    bn_limb_t ml[BN_LIMB_MAX_LIMBS + 1];
    int n;
    int ret = 0;

    TRY {
        THROW_IF(out == NULL || out_len == NULL || a == NULL ||
                 b == NULL || m == NULL, -1);
        THROW_IF(m_len <= 0 || m_len > DSA_MAX_BYTES, -1);
        THROW_IF(out_cap < m_len, -1);

        n = (m_len + 3) / 4;
        THROW_IF(n <= 0 || n > BN_LIMB_MAX_LIMBS, -1);

        bn_limb_zero(al, n + 1);
        bn_limb_zero(bl, n + 1);
        bn_limb_zero(rl, n + 1);
        bn_limb_zero(ml, n + 1);
        bn_limb_from_be(al, n + 1, a, a_len);
        bn_limb_from_be(bl, n + 1, b, b_len);
        bn_limb_from_be(ml, n + 1, m, m_len);

        bn_limb_add(rl, al, bl, n + 1);
        if (bn_limb_cmp(rl, ml, n + 1) >= 0) {
            bn_limb_sub(rl, rl, ml, n + 1);
        }
        bn_limb_to_be(out, m_len, rl, n + 1);
        *out_len = m_len;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "dsa_add_mod failed");
    }

    return ret;
}

/* out = (a * b) mod m；用 limb 乘法 + bn_mod（大端） */
static int dsa_mul_mod(uint8_t *out, int out_cap, int *out_len,
                       const uint8_t *a, int a_len,
                       const uint8_t *b, int b_len,
                       const uint8_t *m, int m_len)
{
    bn_limb_t al[BN_LIMB_MAX_LIMBS];
    bn_limb_t bl[BN_LIMB_MAX_LIMBS];
    bn_limb_t prod[BN_LIMB_MAX_LIMBS * 2];
    uint8_t prod_be[DSA_MAX_BYTES * 2];
    int n, prod_len;
    int ret = 0;

    TRY {
        THROW_IF(out == NULL || out_len == NULL || a == NULL || b == NULL ||
                 m == NULL, -1);
        THROW_IF(m_len <= 0 || m_len > DSA_MAX_BYTES, -1);
        THROW_IF(out_cap < m_len, -1);

        n = (m_len + 3) / 4;
        THROW_IF(n <= 0 || n > BN_LIMB_MAX_LIMBS, -1);

        bn_limb_from_be(al, n, a, a_len);
        bn_limb_from_be(bl, n, b, b_len);
        bn_limb_zero(prod, n * 2);
        bn_limb_mul(prod, al, bl, n);

        prod_len = n * 2 * 4;
        THROW_IF(prod_len > (int)sizeof(prod_be), -1);
        bn_limb_to_be(prod_be, prod_len, prod, n * 2);

        EXEC(bn_mod(out, out_cap, out_len, prod_be, prod_len,
                    (uint8_t *)m, m_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "dsa_mul_mod failed");
    }

    return ret;
}

/* out = a^(-1) mod q，q 为素数：a^(q-2) mod q */
static int dsa_inv_mod(uint8_t *out, int out_cap, int *out_len,
                       const uint8_t *a, int a_len,
                       const uint8_t *q, int q_len)
{
    bn_limb_t ql[BN_LIMB_MAX_LIMBS];
    uint8_t q_minus_2[DSA_MAX_BYTES];
    int n, i;
    uint64_t borrow = 2;
    int ret = 0;

    TRY {
        THROW_IF(out == NULL || out_len == NULL || a == NULL || q == NULL, -1);
        THROW_IF(q_len <= 2 || q_len > DSA_MAX_BYTES, -1);
        THROW_IF(out_cap < q_len, -1);

        n = (q_len + 3) / 4;
        THROW_IF(n > BN_LIMB_MAX_LIMBS, -1);

        bn_limb_from_be(ql, n, q, q_len);
        for (i = 0; i < n && borrow != 0; i++) {
            uint64_t v = (uint64_t)ql[i] - borrow;
            ql[i] = (uint32_t)v;
            borrow = (v >> 63) & 1;
        }
        THROW_IF(borrow != 0, -1);
        bn_limb_to_be(q_minus_2, q_len, ql, n);

        EXEC(bn_mod_exp(out, out_cap, out_len,
                        (uint8_t *)a, a_len,
                        q_minus_2, q_len,
                        (uint8_t *)q, q_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "dsa_inv_mod failed");
    }

    return ret;
}

static int dsa_random_k(uint8_t *k, int *k_len,
                        const uint8_t *q, int q_len)
{
    int ret = 0;

    TRY {
        EXEC(rng_bytes(k, q_len));
        EXEC(bn_mod(k, q_len, k_len, k, q_len, (uint8_t *)q, q_len));
        THROW_IF(dsa_is_zero(k, q_len), -1);
    } CATCH (ret) {
    }

    return ret;
}

static int dsa_cmp_be(const uint8_t *a, int a_len,
                      const uint8_t *b, int b_len)
{
    while (a_len > 0 && a[0] == 0) {
        a++;
        a_len--;
    }
    while (b_len > 0 && b[0] == 0) {
        b++;
        b_len--;
    }
    if (a_len != b_len) {
        return a_len > b_len ? 1 : -1;
    }
    if (a_len == 0) {
        return 0;
    }

    return memcmp(a, b, (size_t)a_len);
}

static int dsa_in_range(const uint8_t *v, int v_len,
                        const uint8_t *q, int q_len)
{
    if (dsa_is_zero(v, v_len)) {
        return 0;
    }

    return dsa_cmp_be(v, v_len, q, q_len) < 0;
}

int dsa_sign(int hash_alg,
             const uint8_t *p, int p_len,
             const uint8_t *q, int q_len,
             const uint8_t *g, int g_len,
             const uint8_t *x, int x_len,
             const uint8_t *msg, int msg_len,
             uint8_t *sig, int *sig_len)
{
    uint8_t z[DSA_MAX_BYTES], z_mod[DSA_MAX_BYTES];
    uint8_t k[DSA_MAX_BYTES], gk[DSA_MAX_BYTES];
    uint8_t r[DSA_MAX_BYTES], xr[DSA_MAX_BYTES], sum[DSA_MAX_BYTES];
    uint8_t kinv[DSA_MAX_BYTES], s[DSA_MAX_BYTES];
    int z_mod_len = 0;
    int gk_len = 0, r_len = 0, xr_len = 0, sum_len = 0;
    int kinv_len = 0, s_len = 0, k_len = 0;
    int attempt, ret = 0;

    TRY {
        THROW_IF(p == NULL || q == NULL || g == NULL || x == NULL ||
                 msg == NULL || sig == NULL || sig_len == NULL, -1);
        THROW_IF(p_len <= 0 || p_len > DSA_MAX_BYTES, -1);
        THROW_IF(q_len <= 0 || q_len > DSA_MAX_BYTES, -1);
        THROW_IF(*sig_len < 2 * q_len, -1);

        EXEC(dsa_hash_z(hash_alg, msg, msg_len, q, q_len, z));
        /* 哈希截断后可能 >= q，先归约到 [0, q) */
        EXEC(bn_mod(z_mod, sizeof(z_mod), &z_mod_len, z, q_len,
                    (uint8_t *)q, q_len));
        memcpy(z, z_mod, (size_t)q_len);

        for (attempt = 0; attempt < 32; attempt++) {
            k_len = 0;
            if (dsa_random_k(k, &k_len, q, q_len) < 0) {
                continue;
            }

            EXEC(bn_mod_exp(gk, sizeof(gk), &gk_len,
                            (uint8_t *)g, g_len, k, k_len,
                            (uint8_t *)p, p_len));
            EXEC(bn_mod(r, sizeof(r), &r_len, gk, gk_len,
                        (uint8_t *)q, q_len));
            if (dsa_is_zero(r, q_len)) {
                continue;
            }

            EXEC(dsa_mul_mod(xr, sizeof(xr), &xr_len,
                             x, x_len, r, q_len, q, q_len));
            EXEC(dsa_add_mod(sum, sizeof(sum), &sum_len,
                             z, q_len, xr, q_len, q, q_len));
            EXEC(dsa_inv_mod(kinv, sizeof(kinv), &kinv_len,
                             k, k_len, q, q_len));
            EXEC(dsa_mul_mod(s, sizeof(s), &s_len,
                             kinv, q_len, sum, q_len, q, q_len));
            if (dsa_is_zero(s, q_len)) {
                continue;
            }

            memcpy(sig, r, (size_t)q_len);
            memcpy(sig + q_len, s, (size_t)q_len);
            *sig_len = 2 * q_len;
            ret = 1;
            break;
        }

        THROW_IF(ret != 1, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "dsa_sign failed");
    }

    return ret;
}

int dsa_verify(int hash_alg,
               const uint8_t *p, int p_len,
               const uint8_t *q, int q_len,
               const uint8_t *g, int g_len,
               const uint8_t *y, int y_len,
               const uint8_t *msg, int msg_len,
               const uint8_t *sig, int sig_len)
{
    const uint8_t *r, *s;
    uint8_t z[DSA_MAX_BYTES], w[DSA_MAX_BYTES];
    uint8_t u1[DSA_MAX_BYTES], u2[DSA_MAX_BYTES];
    uint8_t t1[DSA_MAX_BYTES], t2[DSA_MAX_BYTES], t[DSA_MAX_BYTES];
    uint8_t v[DSA_MAX_BYTES];
    int w_len = 0, u1_len = 0, u2_len = 0;
    int t1_len = 0, t2_len = 0, t_len = 0, v_len = 0;
    int ret = 0;

    TRY {
        THROW_IF(p == NULL || q == NULL || g == NULL || y == NULL ||
                 msg == NULL || sig == NULL, -1);
        THROW_IF(p_len <= 0 || p_len > DSA_MAX_BYTES, -1);
        THROW_IF(q_len <= 0 || q_len > DSA_MAX_BYTES, -1);
        THROW_IF(sig_len != 2 * q_len, -1);

        r = sig;
        s = sig + q_len;
        THROW_IF(!dsa_in_range(r, q_len, q, q_len), -1);
        THROW_IF(!dsa_in_range(s, q_len, q, q_len), -1);

        EXEC(dsa_hash_z(hash_alg, msg, msg_len, q, q_len, z));

        EXEC(dsa_inv_mod(w, sizeof(w), &w_len, s, q_len, q, q_len));
        EXEC(dsa_mul_mod(u1, sizeof(u1), &u1_len,
                         z, q_len, w, q_len, q, q_len));
        EXEC(dsa_mul_mod(u2, sizeof(u2), &u2_len,
                         r, q_len, w, q_len, q, q_len));

        EXEC(bn_mod_exp(t1, sizeof(t1), &t1_len,
                        (uint8_t *)g, g_len, u1, u1_len,
                        (uint8_t *)p, p_len));
        EXEC(bn_mod_exp(t2, sizeof(t2), &t2_len,
                        (uint8_t *)y, y_len, u2, u2_len,
                        (uint8_t *)p, p_len));
        EXEC(dsa_mul_mod(t, sizeof(t), &t_len,
                         t1, p_len, t2, p_len, p, p_len));
        EXEC(bn_mod(v, sizeof(v), &v_len, t, p_len,
                    (uint8_t *)q, q_len));

        THROW_IF(memcmp(v, r, (size_t)q_len) != 0, -1);
        ret = 1;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "dsa_verify failed");
    }

    return ret;
}

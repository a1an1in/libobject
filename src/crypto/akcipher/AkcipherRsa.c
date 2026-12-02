/**
 * @file AkcipherRsa.c
 * @Synopsis  RSA 非对称加解密（PKCS#1 v1.5，Akcipher 实现）
 */
#include <stdlib.h>
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/crypto/AkcipherRsa.h>
#include <libobject/core/utils/bn/big_number.h>
#include <libobject/core/utils/bn/bn_limb.h>
#include <libobject/core/utils/random/rng.h>

#define AKCIPHER_RSA_MAX_BYTES (AKCIPHER_RSA_MAX_BITS / 8)
#define AKCIPHER_RSA_E_LEN 3

static const uint8_t akcipher_rsa_e[AKCIPHER_RSA_E_LEN] = { 0x01, 0x00, 0x01 };

static void akcipher_rsa_key_clear(akcipher_rsa_key_t *key)
{
    if (key == NULL) {
        return;
    }

    free(key->n);
    free(key->e);
    free(key->d);
    memset(key, 0, sizeof(*key));
}

static int akcipher_rsa_set_key(akcipher_rsa_key_t *key,
                                const uint8_t *n, int n_len,
                                const uint8_t *e, int e_len,
                                const uint8_t *d, int d_len)
{
    uint8_t *nn = NULL, *ee = NULL, *dd = NULL;
    int ret = 0;

    TRY {
        THROW_IF(key == NULL || n == NULL || e == NULL, -1);
        THROW_IF(n_len <= 0 || e_len <= 0, -1);
        THROW_IF(d_len > 0 && d == NULL, -1);

        nn = malloc((size_t)n_len);
        ee = malloc((size_t)e_len);
        THROW_IF(nn == NULL || ee == NULL, -1);
        memcpy(nn, n, (size_t)n_len);
        memcpy(ee, e, (size_t)e_len);

        if (d_len > 0) {
            dd = malloc((size_t)d_len);
            THROW_IF(dd == NULL, -1);
            memcpy(dd, d, (size_t)d_len);
        }

        free(key->n);
        free(key->e);
        free(key->d);
        key->n = nn;
        key->n_len = n_len;
        key->e = ee;
        key->e_len = e_len;
        key->d = dd;
        key->d_len = d_len;
        nn = ee = dd = NULL;
    } CATCH (ret) {
        free(nn);
        free(ee);
        free(dd);
    }

    return ret;
}

static uint32_t akcipher_rsa_mod_inverse_u32(uint32_t a, uint32_t m)
{
    int64_t t = 0, newt = 1;
    uint32_t r = m, newr = a;

    while (newr != 0) {
        uint32_t q = r / newr;
        int64_t tmp;

        tmp = t - (int64_t)q * newt;
        t = newt;
        newt = tmp;

        tmp = (int64_t)r - (int64_t)q * newr;
        r = newr;
        newr = (uint32_t)tmp;
    }

    if (r > 1) {
        return 0;
    }
    if (t < 0) {
        t += m;
    }

    return (uint32_t)t;
}

static uint32_t akcipher_rsa_mod_u32(const bn_limb_t *a, int n, uint32_t m)
{
    uint64_t r = 0;
    int i;

    for (i = n - 1; i >= 0; i--) {
        r = ((r << 32) | a[i]) % m;
    }

    return (uint32_t)r;
}

static int akcipher_rsa_trim_be(const uint8_t *buf, int len, int *start)
{
    int i = 0;

    while (i < len - 1 && buf[i] == 0) {
        i++;
    }
    *start = i;

    return len - i;
}

static int akcipher_rsa_generate(AkcipherRsa *cipher, int bits)
{
    uint8_t p[AKCIPHER_RSA_MAX_BYTES / 2];
    uint8_t q[AKCIPHER_RSA_MAX_BYTES / 2];
    uint8_t n_be[AKCIPHER_RSA_MAX_BYTES];
    uint8_t d[AKCIPHER_RSA_MAX_BYTES];
    bn_limb_t p_l[BN_LIMB_MAX_LIMBS];
    bn_limb_t q_l[BN_LIMB_MAX_LIMBS];
    bn_limb_t p1_l[BN_LIMB_MAX_LIMBS];
    bn_limb_t q1_l[BN_LIMB_MAX_LIMBS];
    bn_limb_t one_l[BN_LIMB_MAX_LIMBS];
    bn_limb_t n_l[BN_LIMB_MAX_LIMBS * 2];
    bn_limb_t phi_l[BN_LIMB_MAX_LIMBS * 2];
    bn_limb_t t_l[BN_LIMB_MAX_LIMBS * 2 + 1];
    bn_limb_t d_l[BN_LIMB_MAX_LIMBS * 2 + 1];
    int p_size = 0, q_size = 0;
    int p_bits, q_bits, p_bytes, q_bytes, max_limbs;
    int n_be_len, n_start, n_len, phi_len, d_len, d_start;
    int attempt, cmp, i, d_limbs;
    uint32_t rem, inv, k;
    uint64_t carry, rem64;
    int ret = 0;

    TRY {
        THROW_IF(cipher == NULL, -1);

        if (bits == 0) {
            bits = AKCIPHER_RSA_DEFAULT_BITS;
        }
        THROW_IF(bits < AKCIPHER_RSA_MIN_BITS ||
                 bits > AKCIPHER_RSA_MAX_BITS, -1);

        p_bits = bits / 2;
        q_bits = bits - p_bits;
        p_bytes = (p_bits + 7) / 8;
        q_bytes = (q_bits + 7) / 8;
        max_limbs = ((p_bytes > q_bytes ? p_bytes : q_bytes) + 3) / 4;
        THROW_IF(max_limbs <= 0 || max_limbs > BN_LIMB_MAX_LIMBS, -1);

        n_be_len = max_limbs * 2 * 4;
        THROW_IF(n_be_len > (int)sizeof(n_be), -1);

        for (attempt = 0; attempt < 32; attempt++) {
            p_size = q_size = 0;
            if (bn_prime(p, sizeof(p), &p_size, p_bits) < 0) {
                dbg_str(DBG_ERROR, "rsa gen: prime p failed");
                continue;
            }
            if (bn_prime(q, sizeof(q), &q_size, q_bits) < 0) {
                dbg_str(DBG_ERROR, "rsa gen: prime q failed");
                continue;
            }
            if (bn_cmp(p, p_size, q, q_size, &cmp) < 0 || cmp == 0) {
                continue;
            }

            /* 用 limb 层做 p-1 / q-1 / n / phi，避免字节序混用 */
            bn_limb_zero(p_l, max_limbs);
            bn_limb_zero(q_l, max_limbs);
            bn_limb_from_be(p_l, max_limbs, p, p_size);
            bn_limb_from_be(q_l, max_limbs, q, q_size);

            bn_limb_zero(one_l, max_limbs);
            one_l[0] = 1;

            bn_limb_copy(p1_l, p_l, max_limbs);
            bn_limb_copy(q1_l, q_l, max_limbs);
            bn_limb_sub(p1_l, p1_l, one_l, max_limbs);
            bn_limb_sub(q1_l, q1_l, one_l, max_limbs);

            bn_limb_zero(n_l, max_limbs * 2);
            bn_limb_zero(phi_l, max_limbs * 2);
            bn_limb_mul(n_l, p_l, q_l, max_limbs);
            bn_limb_mul(phi_l, p1_l, q1_l, max_limbs);

            rem = akcipher_rsa_mod_u32(phi_l, max_limbs * 2,
                                       (uint32_t)0x00010001);
            if (rem == 0) {
                continue;              /* gcd(e, phi) != 1 */
            }

            bn_limb_to_be(n_be, n_be_len, n_l, max_limbs * 2);
            n_len = akcipher_rsa_trim_be(n_be, n_be_len, &n_start);
            phi_len = n_be_len;

            inv = akcipher_rsa_mod_inverse_u32(rem, (uint32_t)0x00010001);
            if (inv == 0) {
                continue;
            }
            k = (uint32_t)(0x00010001 - inv) % 0x00010001;
            if (k == 0) {
                continue;
            }

            /* d = (1 + k*phi) / e，选择 k 使分子整除 e */
            carry = 0;
            for (i = 0; i < max_limbs * 2; i++) {
                uint64_t v = (uint64_t)phi_l[i] * k + carry;
                t_l[i] = (uint32_t)v;
                carry = v >> 32;
            }
            t_l[max_limbs * 2] = (uint32_t)carry;

            carry = 1;
            for (i = 0; i <= max_limbs * 2; i++) {
                uint64_t v = (uint64_t)t_l[i] + carry;
                t_l[i] = (uint32_t)v;
                carry = v >> 32;
                if (carry == 0) {
                    break;
                }
            }
            if (carry != 0) {
                continue;
            }

            rem64 = 0;
            for (i = max_limbs * 2; i >= 0; i--) {
                uint64_t cur = (rem64 << 32) | t_l[i];
                d_l[i] = (uint32_t)(cur / 0x00010001);
                rem64 = cur % 0x00010001;
            }
            if (rem64 != 0) {
                continue;
            }

            d_limbs = max_limbs * 2 + 1;
            while (d_limbs > 1 && d_l[d_limbs - 1] == 0) {
                d_limbs--;
            }
            bn_limb_to_be(d, phi_len, d_l, d_limbs);
            d_len = akcipher_rsa_trim_be(d, phi_len, &d_start);
            if (d_len <= 0) {
                continue;
            }

            EXEC(akcipher_rsa_set_key(&cipher->pub,
                                      n_be + n_start, n_len,
                                      akcipher_rsa_e, AKCIPHER_RSA_E_LEN,
                                      NULL, 0));
            EXEC(akcipher_rsa_set_key(&cipher->priv,
                                      n_be + n_start, n_len,
                                      akcipher_rsa_e, AKCIPHER_RSA_E_LEN,
                                      d + d_start, d_len));
            cipher->has_keys = 1;
            ret = 1;
            break;
        }

        THROW_IF(ret != 1, -1);
    } CATCH (ret) {
        akcipher_rsa_key_clear(&cipher->pub);
        akcipher_rsa_key_clear(&cipher->priv);
        cipher->has_keys = 0;
        dbg_str(DBG_ERROR, "akcipher_rsa_generate failed, bits:%d", bits);
    }

    return ret;
}

static int akcipher_rsa_pkcs1_encrypt(const akcipher_rsa_key_t *key,
                                      const u8 *in, u32 in_len,
                                      u8 *out, u32 *out_len)
{
    uint8_t *em = NULL;
    uint8_t b;
    int k, ps_len, i, out_size;
    int ret = 0;

    TRY {
        THROW_IF(key == NULL || key->n == NULL || key->e == NULL, -1);
        THROW_IF(in == NULL || out == NULL || out_len == NULL, -1);

        k = key->n_len;
        THROW_IF(k < 11 || in_len > (u32)(k - 11), -1);
        THROW_IF(*out_len < (u32)k, -1);

        em = malloc((size_t)k);
        THROW_IF(em == NULL, -1);

        em[0] = 0x00;
        em[1] = 0x02;
        ps_len = k - (int)in_len - 3;
        for (i = 0; i < ps_len; i++) {
            do {
                EXEC(rng_bytes(&b, 1));
            } while (b == 0);
            em[2 + i] = b;
        }
        em[2 + ps_len] = 0x00;
        memcpy(em + 3 + ps_len, in, (size_t)in_len);

        out_size = (int)*out_len;
        EXEC(bn_mod_exp(out, (int)*out_len, &out_size,
                        em, k, key->e, key->e_len, key->n, k));
        THROW_IF(out_size != k, -1);
        *out_len = (u32)k;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "akcipher_rsa_encrypt failed");
    }

    free(em);

    return ret;
}

static int akcipher_rsa_pkcs1_decrypt(const akcipher_rsa_key_t *key,
                                      const u8 *in, u32 in_len,
                                      u8 *out, u32 *out_len)
{
    uint8_t *em = NULL;
    int k, em_size, i, sep = -1;
    u32 msg_len;
    int ret = 0;

    TRY {
        THROW_IF(key == NULL || key->n == NULL || key->d == NULL, -1);
        THROW_IF(in == NULL || out == NULL || out_len == NULL, -1);

        k = key->n_len;
        THROW_IF((int)in_len != k, -1);

        em = malloc((size_t)k);
        THROW_IF(em == NULL, -1);

        em_size = k;
        EXEC(bn_mod_exp(em, k, &em_size,
                        (uint8_t *)in, (int)in_len,
                        key->d, key->d_len, key->n, k));
        THROW_IF(em_size != k, -1);

        THROW_IF(em[0] != 0x00 || em[1] != 0x02, -1);
        for (i = 2; i < k; i++) {
            if (em[i] == 0x00) {
                sep = i;
                break;
            }
        }
        THROW_IF(sep < 10, -1);            /* PS 至少 8 字节 */

        msg_len = (u32)(k - sep - 1);
        THROW_IF(*out_len < msg_len, -1);
        memcpy(out, em + sep + 1, msg_len);
        *out_len = msg_len;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "akcipher_rsa_decrypt failed");
    }

    free(em);

    return ret;
}

static int __construct(AkcipherRsa *cipher, char *init_str)
{
    memset(&cipher->pub, 0, sizeof(cipher->pub));
    memset(&cipher->priv, 0, sizeof(cipher->priv));
    cipher->has_keys = 0;

    return 0;
}

static int __deconstruct(AkcipherRsa *cipher)
{
    akcipher_rsa_key_clear(&cipher->pub);
    akcipher_rsa_key_clear(&cipher->priv);
    cipher->has_keys = 0;

    return 0;
}

static int __generate_keys(AkcipherRsa *cipher, int key_len)
{
    int ret = 0;

    TRY {
        THROW_IF(cipher == NULL, -1);

        akcipher_rsa_key_clear(&cipher->pub);
        akcipher_rsa_key_clear(&cipher->priv);
        cipher->has_keys = 0;

        EXEC(akcipher_rsa_generate(cipher, key_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "AkcipherRsa generate_keys failed");
    }

    return ret;
}

static int __get_public_key(AkcipherRsa *cipher, void **key)
{
    if (cipher == NULL || key == NULL || !cipher->has_keys ||
        cipher->pub.n == NULL) {
        return -1;
    }

    *key = &cipher->pub;

    return 1;
}

static int __get_private_key(AkcipherRsa *cipher, void **key)
{
    if (cipher == NULL || key == NULL || !cipher->has_keys ||
        cipher->priv.n == NULL) {
        return -1;
    }

    *key = &cipher->priv;

    return 1;
}

static int __compare_keys(AkcipherRsa *cipher, void *key1, void *key2)
{
    akcipher_rsa_key_t *k1 = (akcipher_rsa_key_t *)key1;
    akcipher_rsa_key_t *k2 = (akcipher_rsa_key_t *)key2;

    (void)cipher;

    if (k1 == NULL || k2 == NULL || k1->n == NULL || k2->n == NULL) {
        return -1;
    }
    if (k1->n_len != k2->n_len ||
        memcmp(k1->n, k2->n, (size_t)k1->n_len) != 0) {
        return 0;
    }
    if (k1->e_len != k2->e_len ||
        memcmp(k1->e, k2->e, (size_t)k1->e_len) != 0) {
        return 0;
    }

    return 1;
}

static int __encrypt(AkcipherRsa *cipher, akcipher_key_type_e type,
                     const u8 *in, const u32 in_len,
                     u8 *out, u32 *out_len)
{
    int ret = 0;

    TRY {
        THROW_IF(cipher == NULL || !cipher->has_keys, -1);
        THROW_IF(type != AKCIPHER_KEY_TYPE_PUBLIC, -1);
        EXEC(akcipher_rsa_pkcs1_encrypt(&cipher->pub, in, in_len,
                                        out, out_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "AkcipherRsa encrypt failed");
    }

    return ret;
}

static int __decrypt(AkcipherRsa *cipher, akcipher_key_type_e type,
                     const u8 *in, const u32 in_len,
                     u8 *out, u32 *out_len)
{
    int ret = 0;

    TRY {
        THROW_IF(cipher == NULL || !cipher->has_keys, -1);
        THROW_IF(type != AKCIPHER_KEY_TYPE_PRIVATE, -1);
        EXEC(akcipher_rsa_pkcs1_decrypt(&cipher->priv, in, in_len,
                                        out, out_len));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "AkcipherRsa decrypt failed");
    }

    return ret;
}

DEFINE_CLASS(
    EXTENDS(AkcipherRsa, Akcipher),
    Class_NFunc_Entry(construct, __construct),
    Class_NFunc_Entry(deconstruct, __deconstruct),
    Class_VFunc_Entry(generate_keys, __generate_keys),
    Class_VFunc_Entry(get_public_key, __get_public_key),
    Class_VFunc_Entry(get_private_key, __get_private_key),
    Class_VFunc_Entry(compare_keys, __compare_keys),
    Class_VFunc_Entry(encrypt, __encrypt),
    Class_VFunc_Entry(decrypt, __decrypt)
);

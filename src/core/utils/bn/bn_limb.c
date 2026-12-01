/**
 * @file bn_limb.c
 * @Synopsis  大数 limb（32-bit 字）核心算术层 + Montgomery 模幂
 *
 * 表示：uint32_t 数组，低位字在前（little-endian word order）。
 * 该文件不依赖 big_number.c 的字节串实现，二者通过 from_be/to_be 衔接。
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/core/utils/bn/bn_limb.h>

void bn_limb_zero(bn_limb_t *a, int n)
{
    if (a == NULL || n <= 0) {
        return;
    }
    memset(a, 0, (size_t)n * sizeof(bn_limb_t));
}

void bn_limb_copy(bn_limb_t *dst, const bn_limb_t *src, int n)
{
    if (dst == NULL || src == NULL || n <= 0) {
        return;
    }
    memmove(dst, src, (size_t)n * sizeof(bn_limb_t));
}

int bn_limb_is_zero(const bn_limb_t *a, int n)
{
    int i;

    if (a == NULL || n <= 0) {
        return 1;
    }
    for (i = 0; i < n; i++) {
        if (a[i] != 0) {
            return 0;
        }
    }

    return 1;
}

int bn_limb_cmp(const bn_limb_t *a, const bn_limb_t *b, int n)
{
    int i;

    for (i = n - 1; i >= 0; i--) {
        if (a[i] != b[i]) {
            return (a[i] > b[i]) ? 1 : -1;
        }
    }

    return 0;
}

int bn_limb_bit_length(const bn_limb_t *a, int n)
{
    int i, bits = 0;
    bn_limb_t v;

    for (i = n - 1; i >= 0; i--) {
        if (a[i] != 0) {
            v = a[i];
            while (v != 0) {
                v >>= 1;
                bits++;
            }
            return i * 32 + bits;
        }
    }

    return 0;
}

int bn_limb_bit(const bn_limb_t *a, int n, int bit)
{
    if (bit < 0 || (bit >> 5) >= n) {
        return 0;
    }

    return (int)((a[bit >> 5] >> (bit & 31)) & 1u);
}

void bn_limb_shr(bn_limb_t *a, int n, int bits)
{
    int word_shift, bit_shift, i;

    if (a == NULL || n <= 0 || bits <= 0) {
        return;
    }
    word_shift = bits / 32;
    bit_shift = bits % 32;

    if (word_shift >= n) {
        bn_limb_zero(a, n);
        return;
    }

    for (i = 0; i < n; i++) {
        int src = i + word_shift;
        bn_limb_t v = 0;

        if (src < n) {
            v = a[src] >> bit_shift;
            if (bit_shift != 0 && src + 1 < n) {
                v |= a[src + 1] << (32 - bit_shift);
            }
        }
        a[i] = v;
    }
}

int bn_limb_add(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b, int n)
{
    unsigned long long carry = 0;
    int i;

    for (i = 0; i < n; i++) {
        unsigned long long uv = (unsigned long long)a[i] + b[i] + carry;
        r[i] = (bn_limb_t)uv;
        carry = uv >> 32;
    }

    return (int)carry;
}

int bn_limb_sub(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b, int n)
{
    unsigned long long borrow = 0;
    int i;

    for (i = 0; i < n; i++) {
        unsigned long long uv = (unsigned long long)a[i] - b[i] - borrow;
        r[i] = (bn_limb_t)uv;
        borrow = (uv >> 63) & 1;      /* 下溢时 bit63 为 1 */
    }

    return (int)borrow;
}

void bn_limb_mul(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b, int n)
{
    unsigned long long carry, uv;
    int i, j;

    bn_limb_zero(r, 2 * n);

    for (i = 0; i < n; i++) {
        carry = 0;
        for (j = 0; j < n; j++) {
            uv = (unsigned long long)r[i + j]
                 + (unsigned long long)a[i] * b[j]
                 + carry;
            r[i + j] = (bn_limb_t)uv;
            carry = uv >> 32;
        }
        r[i + n] = (bn_limb_t)carry;
    }
}

void bn_limb_from_be(bn_limb_t *r, int n, const uint8_t *be, int be_len)
{
    int i;

    bn_limb_zero(r, n);
    for (i = 0; i < be_len; i++) {
        int idx = be_len - 1 - i;                 /* 距最低字节的位置 */
        int limb = idx >> 2;
        if (limb >= n) {
            continue;
        }
        r[limb] |= (bn_limb_t)be[i] << ((idx & 3) * 8);
    }
}

void bn_limb_to_be(uint8_t *be, int be_len, const bn_limb_t *a, int n)
{
    int i;

    memset(be, 0, (size_t)be_len);
    for (i = 0; i < be_len; i++) {
        int idx = be_len - 1 - i;
        int limb = idx >> 2;
        if (limb >= n) {
            continue;
        }
        be[i] = (uint8_t)(a[limb] >> ((idx & 3) * 8));
    }
}

uint32_t bn_limb_mont_n0inv(uint32_t m0)
{
    uint32_t x = 1;
    int i;

    /* Newton 迭代：x <- x * (2 - m0*x)，5 次收敛到 32 位逆元 */
    for (i = 0; i < 5; i++) {
        x *= 2 - m0 * x;
    }

    return (uint32_t)(0 - x);
}

void bn_limb_mont_mul(bn_limb_t *r, const bn_limb_t *a, const bn_limb_t *b,
                      const bn_limb_t *m, uint32_t n0inv, int n)
{
    bn_limb_t t[BN_LIMB_MAX_LIMBS + 2];
    unsigned long long uv, carry;
    bn_limb_t extra, mm;
    int i, j;

    bn_limb_zero(t, n + 2);

    for (i = 0; i < n; i++) {
        carry = 0;
        for (j = 0; j < n; j++) {
            uv = (unsigned long long)t[j]
                 + (unsigned long long)a[j] * b[i]
                 + carry;
            t[j] = (bn_limb_t)uv;
            carry = uv >> 32;
        }
        uv = (unsigned long long)t[n] + carry;
        t[n] = (bn_limb_t)uv;
        extra = (bn_limb_t)(uv >> 32);

        mm = (bn_limb_t)((unsigned long long)t[0] * n0inv);
        uv = (unsigned long long)t[0] + (unsigned long long)mm * m[0];
        carry = uv >> 32;
        for (j = 1; j < n; j++) {
            uv = (unsigned long long)t[j]
                 + (unsigned long long)mm * m[j]
                 + carry;
            t[j - 1] = (bn_limb_t)uv;
            carry = uv >> 32;
        }
        uv = (unsigned long long)t[n] + carry;
        t[n - 1] = (bn_limb_t)uv;
        t[n] = extra + (bn_limb_t)(uv >> 32);
    }

    if (t[n] != 0 || bn_limb_cmp(t, m, n) >= 0) {
        bn_limb_sub(t, t, m, n);
    }

    bn_limb_copy(r, t, n);
}

int bn_limb_mont_r2(bn_limb_t *r2, int n, const bn_limb_t *m)
{
    unsigned long long uv, carry;
    int i, bit;
    int ret = 0;

    TRY {
        THROW_IF(r2 == NULL || m == NULL || n <= 0 || n > BN_LIMB_MAX_LIMBS, -1);

        /* 从 1 开始翻倍 64n 次：1 -> 2^(64n) mod m = R^2 mod m */
        bn_limb_zero(r2, n + 1);
        r2[0] = 1;
        for (i = 0; i < 64 * n; i++) {
            carry = 0;
            for (bit = 0; bit <= n; bit++) {
                uv = (unsigned long long)r2[bit] * 2 + carry;
                r2[bit] = (bn_limb_t)uv;
                carry = uv >> 32;
            }
            if (r2[n] != 0 || bn_limb_cmp(r2, m, n) >= 0) {
                bn_limb_sub(r2, r2, m, n);
                r2[n] = 0;
            }
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_limb_mont_r2 failed, n:%d", n);
    }

    return ret;
}

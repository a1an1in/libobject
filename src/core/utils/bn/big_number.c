/**
 * @file big_number.c
 * @Synopsis  
 * @author alan lin
 * @version 
 * @date 2022-08-11
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <libobject/core/utils/bn/big_number.h>
#include <libobject/core/utils/registry/registry.h>
#include <libobject/core/try.h>
#include <libobject/core/utils/bn/bn_limb.h>
#include <libobject/core/utils/random/rng.h>

int bn_cmp(uint8_t *n1, int n1_len, uint8_t *n2, int n2_len, int *out) 
{
    int ret, i;

    TRY {
        THROW_IF(n1 == NULL || n2 == NULL, -1);

        if (n1_len > n2_len) {
            *out = 1;
            return 1;
        } else if (n1_len < n2_len) {
            *out = -1;
            return 1;
        }

        for (i = n1_len; i > 0; i--) {
            if (n1[i - 1] > n2[i - 1]) {
                *out = 1;
                return 1;
            }
            if (n1[i - 1] < n2[i - 1]) {
                *out = -1;
                return 1;
            }
        }
        *out = 0;
        THROW(1);
    } CATCH (ret) {
    }

    return ret;
}

/* 计算big number 有多少位， 因为高位有可能是0 */
int bn_size(uint8_t *dest, int dest_len, int *len)
{
    int i;

    for (i = dest_len - 1; i >= 0; i--) {
        if (dest[i] != 0) {
            break;
        }
    }

    if (i >= 0) {
        *len = i + 1;
    } else {
        *len = 0;
    }
    
    return 1;
}

int bn_add(uint8_t *dest, int dest_len, int *dest_size, uint8_t *add, int add_size) 
{
    uint8_t *n1, *n2, t1, t2, diff, l, i, carry = 0;
    int ret;

    TRY {
        THROW_IF(dest_size == NULL || dest == NULL || add == NULL, -1);
        THROW_IF(dest_len < (*dest_size > add_size ? *dest_size : add_size) + 1, -1);

        if (*dest_size >= add_size) {
            n1 = dest;
            n2 = add;
            diff = *dest_size - add_size;
        } else {
            n2 = dest;
            n1 = add;
            diff = add_size - *dest_size;
        }

        /* 1. compute the same len part */
        l = *dest_size > add_size ? add_size : *dest_size;
        for (i = 0; i < l; i++) {
            t1 = n1[0];
            t1 = (t1 + carry) & 0xff;
            carry = (t1 < carry);
            t2 = (t1 + n2[0]) & 0xff;
            carry += (t2 < t1);
            dest[0] = t2;
            dest++;
            n1++;
            n2++;
        }

        /* 2. compute the longer len part */
        while (diff--) {
            t1 = *(n1++);
            t2 = (t1 + carry) & 0xff;
            (*dest++) = t2;
            carry &= (t2 == 0);
        }
        *dest = carry;
        *dest_size += carry;
    } CATCH (ret) {
    }

    return ret;
}

int bn_sub(uint8_t *dest, int dest_len, int *dest_size, int *neg_flag, uint8_t *sub, int sub_size) 
{
    uint8_t *n1, *n2, t1, t2, diff, l, i, carry = 0;
    int max_size, ret;

    TRY {
        THROW_IF(dest == NULL || dest_size == NULL || sub == NULL, -1);
        max_size = *dest_size > sub_size ? *dest_size : sub_size;
        THROW_IF(dest_len < max_size, -1);

        EXEC(bn_cmp(dest, *dest_size, sub, sub_size, &ret));
        if (ret >= 0) {
            n1 = dest;
            n2 = sub;
            diff = *dest_size - sub_size;
        } else {
            n2 = dest;
            n1 = sub;
            diff = sub_size - *dest_size;
            *neg_flag = 1;
        }
        /* 1. compute the same len part */
        l = *dest_size > sub_size ? sub_size : *dest_size;
        for (i = 0; i < l; i++) {
            t1 = n1[0];
            t2 = n2[0];
            dest[0] = (t1 - t2 - carry) & 0xff;
            if (t1 != t2)
                carry = (t1 < t2);
            dest++;
            n1++;
            n2++;
        }

        /* 2. compute the longer len part */
        while (diff--) {
            t1 = *(n1++);
            t2 = (t1 - carry) & 0xff;
            (*dest++) = t2;
            carry &= (t2 == 0);
        }

        /* 3. compute number size */
        while (max_size && *(--dest) == 0) {
            max_size--;
        }
        
        *dest_size = max_size;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "max_size:%d, dest_len=%d", max_size, dest_len);
    }

    return ret;
}

int bn_mul_u32(uint32_t *dest, int dest_len, uint32_t *a, int a_size, uint32_t word)
{
    int count, ret;
    uint32_t result, t1, t2, carry = 0;
    uint8_t *base = (uint8_t *)dest, *p1, *p2;

    TRY {
        count = (a_size + sizeof(int) - 1) / sizeof(int);

        while (count) {
            p1 = (uint8_t *)dest;
            p2 = (uint8_t *)a;
            t1 = p1[3] << 24 | p1[2] << 16 | p1[1] << 8 | p1[0];

            if (a_size >= 4) {
                t2 = p2[3] << 24 | p2[2] << 16 | p2[1] << 8 | p2[0];
            } else if (a_size == 3) {
                t2 = p2[2] << 16 | p2[1] << 8 | p2[0];
            } else if (a_size == 2) {
                t2 = p2[1] << 8 | p2[0];
            } else if (a_size == 1) {
                t2 = p2[0];
            } else {
                THROW(-1);
            }
            
            // dbg_str(DBG_DETAIL, "bn_mul_u32, t1:%x t2:%x, word:%x, carry:%x", t1, t2, word, carry);
            BN_MUL_U32(t1, t2, word, carry);
            /* dest_len 是字节数; carry/dword 直接整 4 字节写会越界写出
             * dest_len 后的闲置字节 (如 result[11]), 踩到相邻栈变量
             * (Linux 靠 padding 掩盖了这个问题, Windows 上必现). 按字节
             * 限界写入, 越界部分丢弃 */
            {
                int off = (int)((uint8_t *)dest - base);
                int j;
                for (j = 0; j < 4 && off + j < dest_len; j++) {
                    ((uint8_t *)dest)[j] = (uint8_t)(t1 >> (8 * j));
                }
            }
            dest++;
            a++;
            count--;
            a_size -= sizeof(int);
        }

        if (carry > 0) {
            int off = (int)((uint8_t *)dest - base);
            int j;
            for (j = 0; j < 4 && off + j < dest_len; j++) {
                ((uint8_t *)dest)[j] = (uint8_t)(carry >> (8 * j));
            }
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "a_size:%x, word:%x, carry:%x, count:%x", 
                a_size, word, carry, count);
        dbg_buf(DBG_ERROR, "bn_mul_u32 multiplier:", a, a_size);
    }

    return ret;
}

int bn_mul(uint8_t *dest, int dest_len, int *dest_size, uint8_t *a, int a_size, uint8_t *b, int b_size)
{
    int ret, len, i, len_bak;
    uint8_t *tmp;
    uint32_t value;

    TRY {
        THROW_IF(dest == NULL || a == NULL || b == NULL, -1);

        EXEC(bn_size(a, a_size, &a_size));
        EXEC(bn_size(b, b_size, &b_size));
        THROW_IF(dest_len < a_size + b_size, -1);
        len_bak = dest_len;

        if (a_size < b_size) {
            tmp = a;
            len = a_size;
            a = b;
            a_size = b_size;
            b = tmp;
            b_size = len;
        }

        THROW_IF(b_size <= 0, 0);

        for (i = 0; b_size > 0; b_size -= 4) {
            if (b_size >= 4) {
                value = b[i + 3] << 24 | b[i + 2] << 16 | b[i + 1] << 8 | b[i + 0];
            } else if (b_size == 3) {
                value = b[i + 2] << 16 | b[i + 1] << 8 | b[i + 0];
            } else if (b_size == 2) {
                value = b[i + 1] << 8 | b[i + 0];
            } else if (b_size == 1) {
                value = b[i + 0];
            } else {
                THROW(-1);
            }
            
            // dbg_str(DBG_DETAIL, "bn_mul_u32 value:%x", value);
            // dbg_buf(DBG_DETAIL, "bn_mul_u32 a:", a, a_size);
            EXEC(bn_mul_u32(dest + i, dest_len - i, a, a_size, value));
            // dbg_buf(DBG_DETAIL, "result:", dest + i, dest_len - i);
            i += 4;
        }

        EXEC(bn_size(dest, len_bak, dest_size));
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "dest_len:%d, a_size:%d, b_size:%d, i:%d", dest_len, a_size, b_size, i);
    }

    return ret;
}

int bn_div(uint8_t *quotient, int quotient_len, int *quotient_size, 
           uint8_t *remainder, int remainder_len, int *remainder_size,
           uint8_t *dividend, int dividend_size, uint8_t *divisor, int divisor_size)
{
    int ret = 0, len, i, len_bak, multiple, tmp_size, dividend_len;
    int *neg_flag, compare_result;
    uint8_t *tmp, tmp_len;
    uint32_t value;

    TRY {
        THROW_IF(quotient == NULL || remainder == NULL, -1);
        THROW_IF(remainder_len < dividend_size || quotient_len < dividend_size, -1);

        dividend_len = dividend_size;
        tmp = remainder;
        tmp_len = remainder_len;
        EXEC(bn_size(dividend, dividend_size, &dividend_size));
        EXEC(bn_size(divisor, divisor_size, &divisor_size));
        EXEC(bn_cmp(dividend, dividend_size, divisor, divisor_size, &ret));
        if (ret < 0) {
            quotient[0] = 0;
            THROW(1);
        } else if (ret == 0) {
            quotient[0] = 1;
            dividend_size = 0;  // inorder to copy remainder
            THROW(1);
        }

        for (i = dividend_size - divisor_size; i >= 0; i = dividend_size - divisor_size) {
            /* 1. 猜测商的最高位 */
            dbg_buf(DBG_DETAIL, "bn_div dividend:", dividend, dividend_len);
            dbg_str(DBG_DETAIL, "bn_div dividend size:%d", dividend_size);
            EXEC(bn_cmp(dividend + dividend_size - divisor_size, divisor_size, divisor, divisor_size, &compare_result));
            if (compare_result >= 0) {
                multiple = dividend[dividend_size - 1] / divisor[divisor_size - 1];
            } else if (dividend_size >= 2) {
                multiple = (dividend[dividend_size - 1] << 8 |  dividend[dividend_size - 2]) / divisor[divisor_size - 1];
                i--;
            } else {THROW(1);}
            
            /* 2. 计算商的最高位倍数 */
            do {
                memset(tmp, 0, tmp_len);
                EXEC(bn_mul_u32(tmp, tmp_len, divisor, divisor_size, multiple));
                EXEC(bn_size(tmp, tmp_len, &tmp_size));
                THROW_IF(dividend_size < tmp_size, 1);
                EXEC(bn_cmp(dividend + dividend_size - tmp_size, tmp_size, tmp, tmp_size, &compare_result));
                if (compare_result >= 0) { break; }
                multiple--;
            } while (multiple > 0);

            /* 3. 减去倍数被除数，然后产生新的被除数，进入下一次循环, 直到被除数小于除数 */
            THROW_IF(multiple == 0, -1);
            quotient[i] = multiple;
            memset(tmp, 0, remainder_len);
            EXEC(bn_mul(tmp, tmp_len, &tmp_size, divisor, divisor_size, quotient, i + 1));
            EXEC(bn_size(tmp, tmp_len, &tmp_size));
            dbg_buf(DBG_DETAIL, "bn_div tmp:", tmp, tmp_size);
            EXEC(bn_sub(dividend, dividend_size, &dividend_size, &neg_flag, tmp, tmp_size));
            dbg_str(DBG_INFO, "bn_div multiple:%x", multiple);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "remainder_len:%d", remainder_len);
        dbg_str(DBG_ERROR, "tmp_len:%d", tmp_len);
        dbg_str(DBG_ERROR, "dividend_len:%d", dividend_len);
        dbg_str(DBG_ERROR, "dividend_size:%d", dividend_size);
        dbg_str(DBG_ERROR, "tmp_size:%d", tmp_size);
        dbg_buf(DBG_ERROR, "dividend:", dividend, dividend_size);
        dbg_buf(DBG_ERROR, "divisor:", divisor, divisor_size);
    } FINALLY {
        if (quotient_size) {bn_size(quotient, quotient_len, quotient_size);}
        dbg_str(DBG_DETAIL, "bn_div dividend size:%d", dividend_size);
        
        if (remainder_size) {
            memset(remainder, 0, remainder_len); //需要清空，前面计算tmp有使用过。
            memcpy(remainder, dividend, dividend_size);
            dbg_buf(DBG_DETAIL, "bn_div remainder:", remainder, dividend_len);
            *remainder_size = dividend_size;
        }
    }

    return ret;
}

/* ---------------- 素数生成（试除 + Miller-Rabin） ---------------- */

/* 试除用的小素数（候选数 >= 2^15，不会与这些小素数相等） */
static const uint16_t __bn_small_primes[] = {
    3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59,
    61, 67, 71, 73, 79, 83, 89, 97,
};

/* 1=通过试除，0=被小素数整除 */
static int __bn_trial_division(const uint8_t *n, int bytes)
{
    int i, j;

    for (i = 0; i < (int)(sizeof(__bn_small_primes) / sizeof(__bn_small_primes[0])); i++) {
        uint32_t p = __bn_small_primes[i];
        uint32_t rem = 0;

        for (j = 0; j < bytes; j++) {
            rem = (rem * 256u + n[j]) % p;
        }
        if (rem == 0) {
            return 0;
        }
    }

    return 1;
}

/* 在大端字节串里置第 bit 位（bit 0 = 最低字节的最低位） */
static void __bn_set_bit_be(uint8_t *buf, int bytes, int bit)
{
    int idx = bytes - 1 - (bit >> 3);

    if (idx < 0 || idx >= bytes) {
        return;
    }
    buf[idx] |= (uint8_t)(1u << (bit & 7));
}

/* 大端字节串原地减 1（调用方保证 n > 0） */
static void __bn_bytes_sub1(uint8_t *n, int bytes)
{
    int i;

    for (i = bytes - 1; i >= 0; i--) {
        if (n[i] > 0) {
            n[i]--;
            break;
        }
        n[i] = 0xff;
    }
}

/* 大端字节串右移 s 位 */
static void __bn_bytes_shr(const uint8_t *in, int bytes, int s, uint8_t *out)
{
    int i, word = s / 8, bits = s % 8;

    memset(out, 0, (size_t)bytes);
    for (i = 0; i < bytes; i++) {
        int src = i + word;
        uint16_t v;

        if (src >= bytes) {
            break;
        }
        v = in[src];
        if (bits) {
            v >>= bits;
            if (src > 0) {
                v |= (uint16_t)in[src - 1] << (8 - bits);
            }
        }
        out[i] = (uint8_t)v;
    }
}

/*
 * Miller-Rabin 概率素性测试（在 limb/Montgomery 域内完成）：
 *   返回 1 = 可能是素数，0 = 合数，-1 = 内部错误。
 * 随机底数来自 CSPRNG（rng_bytes），范围 [2, n-2]。
 */
static int __bn_is_probable_prime(const uint8_t *n_be, int bytes, int rounds)
{
    bn_limb_t m[BN_LIMB_MAX_LIMBS];
    bn_limb_t nm1[BN_LIMB_MAX_LIMBS];
    bn_limb_t nm2[BN_LIMB_MAX_LIMBS];
    bn_limb_t one[BN_LIMB_MAX_LIMBS];
    bn_limb_t two[BN_LIMB_MAX_LIMBS];
    bn_limb_t d[BN_LIMB_MAX_LIMBS];
    bn_limb_t a[BN_LIMB_MAX_LIMBS];
    bn_limb_t x[BN_LIMB_MAX_LIMBS];
    bn_limb_t am[BN_LIMB_MAX_LIMBS];
    bn_limb_t r2[BN_LIMB_MAX_LIMBS + 1];
    bn_limb_t mont_one[BN_LIMB_MAX_LIMBS];
    bn_limb_t mont_nm1[BN_LIMB_MAX_LIMBS];
    uint8_t nm1_be[BN_LIMB_MAX_LIMBS * 4];
    uint8_t d_be[BN_LIMB_MAX_LIMBS * 4];
    uint8_t a_be[BN_LIMB_MAX_LIMBS * 4];
    uint32_t n0inv;
    int nlimbs = (bytes + 3) / 4;
    int nbits, excess, s = 0, i, round, top;

    if (bytes <= 0 || bytes > BN_LIMB_MAX_LIMBS * 4) {
        return -1;
    }

    memcpy(nm1_be, n_be, (size_t)bytes);
    __bn_bytes_sub1(nm1_be, bytes);

    /* n-1 = 2^s * d */
    for (i = bytes - 1; i >= 0; i--) {
        uint8_t v = nm1_be[i];
        if (v == 0) {
            s += 8;
            continue;
        }
        while ((v & 1u) == 0) {
            v >>= 1;
            s++;
        }
        break;
    }
    __bn_bytes_shr(nm1_be, bytes, s, d_be);

    bn_limb_from_be(m, nlimbs, n_be, bytes);
    bn_limb_from_be(nm1, nlimbs, nm1_be, bytes);
    bn_limb_from_be(d, nlimbs, d_be, bytes);

    bn_limb_zero(one, nlimbs);
    one[0] = 1;
    bn_limb_zero(two, nlimbs);
    two[0] = 2;
    bn_limb_sub(nm2, nm1, one, nlimbs);          /* n - 2 */

    n0inv = bn_limb_mont_n0inv(m[0]);
    if (bn_limb_mont_r2(r2, nlimbs, m) < 0) {
        return -1;
    }
    bn_limb_mont_mul(mont_one, one, r2, m, n0inv, nlimbs);
    bn_limb_mont_mul(mont_nm1, nm1, r2, m, n0inv, nlimbs);

    nbits = bn_limb_bit_length(m, nlimbs);
    excess = bytes * 8 - nbits;

    for (round = 0; round < rounds; round++) {
        /* 随机底数 a ∈ [2, n-2] */
        for (;;) {
            if (rng_bytes(a_be, bytes) < 0) {
                return -1;
            }
            if (excess > 0) {
                a_be[0] &= (uint8_t)(0xff >> excess);
            }
            if (a_be[0] == 0 && bytes > 1) {
                continue;
            }
            bn_limb_from_be(a, nlimbs, a_be, bytes);
            if (bn_limb_cmp(a, two, nlimbs) < 0 || bn_limb_cmp(a, nm2, nlimbs) > 0) {
                continue;
            }
            break;
        }

        bn_limb_mont_mul(am, a, r2, m, n0inv, nlimbs);

        /* x = a^d（Montgomery 域内的平方-乘） */
        bn_limb_copy(x, mont_one, nlimbs);
        top = bn_limb_bit_length(d, nlimbs);
        for (i = top - 1; i >= 0; i--) {
            bn_limb_mont_mul(x, x, x, m, n0inv, nlimbs);
            if (bn_limb_bit(d, nlimbs, i)) {
                bn_limb_mont_mul(x, x, am, m, n0inv, nlimbs);
            }
        }

        if (bn_limb_cmp(x, mont_one, nlimbs) == 0 || bn_limb_cmp(x, mont_nm1, nlimbs) == 0) {
            continue;
        }

        /* 反复平方，最多 s-1 次，命中 n-1 则通过 */
        for (i = 1; i < s; i++) {
            bn_limb_mont_mul(x, x, x, m, n0inv, nlimbs);
            if (bn_limb_cmp(x, mont_nm1, nlimbs) == 0) {
                break;
            }
        }
        if (i == s) {
            return 0;                            /* 合数 */
        }
    }

    return 1;
}

/*
 * 生成一个恰好 bits 位的随机素数（大端字节串输出，长度为 (bits+7)/8）。
 * 约束：bits ∈ [16, BN_LIMB_MAX_LIMBS*32]；dest_len >= (bits+7)/8。
 * 返回 1=成功，负值=失败。
 */
int bn_prime(uint8_t *dest, int dest_len, int *dest_size, int bits)
{
    int bytes, rounds, attempts = 0;
    int ret = 0;

    TRY {
        THROW_IF(dest == NULL || dest_size == NULL, -1);
        THROW_IF(bits < 16 || bits > BN_LIMB_MAX_LIMBS * 32, -1);
        bytes = (bits + 7) / 8;
        THROW_IF(dest_len < bytes, -1);

        /* 轮数按位长取（参考 FIPS 186-4 的量级，取更保守值） */
        if (bits >= 1536) {
            rounds = 4;
        } else if (bits >= 1024) {
            rounds = 5;
        } else if (bits >= 512) {
            rounds = 8;
        } else {
            rounds = 24;
        }

        for (;;) {
            int r;

            THROW_IF(attempts++ > 200000, -1);

            EXEC(rng_bytes(dest, bytes));
            if (bits % 8) {
                dest[0] &= (uint8_t)(0xff >> (8 - bits % 8));
            }
            __bn_set_bit_be(dest, bytes, bits - 1);   /* 恰好 bits 位 */
            dest[bytes - 1] |= 1;                /* 奇数 */

            if (__bn_trial_division(dest, bytes) != 1) {
                continue;
            }

            r = __bn_is_probable_prime(dest, bytes, rounds);
            THROW_IF(r < 0, -1);
            if (r == 1) {
                break;
            }
        }

        *dest_size = bytes;
    } CATCH (ret) {
    }

    return ret;
}

int bn_rand(uint8_t *dest, int dest_len, int *dest_size, int bits, int top, int bottom)
{
    int bytes;
    int ret = 0;

    TRY {
        THROW_IF(dest == NULL || dest_size == NULL, -1);
        THROW_IF(bits <= 0 || bits > BN_LIMB_MAX_LIMBS * 32, -1);
        bytes = (bits + 7) / 8;
        THROW_IF(dest_len < bytes, -1);

        EXEC(rng_bytes(dest, bytes));

        if (bits % 8) {
            dest[0] &= (uint8_t)(0xff >> (8 - bits % 8));
        }
        if (top == 0) {
            __bn_set_bit_be(dest, bytes, bits - 1);
        } else if (top == 1) {
            __bn_set_bit_be(dest, bytes, bits - 1);
            __bn_set_bit_be(dest, bytes, bits - 2);
        }
        if (bottom) {
            dest[bytes - 1] |= 1;
        }

        *dest_size = bytes;
        dbg_buf(DBG_DETAIL, "rand:", dest, bytes);
    } CATCH (ret) {
    }

    return ret;
}

int bn_to_hex_str(uint8_t *src, int src_len, char *dest, int *dest_len)
{
    int i, len;
    int ret;

    TRY {
        len = *dest_len;
        THROW_IF(src == NULL || dest == NULL || dest_len == NULL, -1);
        THROW_IF(len < src_len, -1);
        for (i = 0; i < src_len; i++) {
            snprintf(dest + strlen(dest), len - strlen(dest), "%02x", src[i]);
        }
        *dest_len = strlen(dest);
    } CATCH (ret) {} FINALLY {
        dbg_str(DBG_VIP, "bn_to_hex_str src_len:%d, dest_len:%d", src_len, len);
    }

    return ret;
}

/*
 * 模幂：dest = base ^ exp mod mod（大端字节串接口，内部使用 limb/Montgomery）。
 *
 * 约束：
 *   - mod 必须为奇数（RSA 的 n、DH 的 p 均满足；这是 Montgomery 的前提）；
 *   - base < mod（RSA 签名值、DH 公钥值天然满足）；
 *   - 输出定长 mod_size（左侧补 0）。
 * 返回 1=成功，负值=失败（与其它 bn_* 一致）。
 */
int bn_mod_exp(uint8_t *dest, int dest_len, int *dest_size,
               uint8_t *base, int base_size,
               uint8_t *exp, int exp_size,
               uint8_t *mod, int mod_size)
{
    bn_limb_t m[BN_LIMB_MAX_LIMBS];
    bn_limb_t b[BN_LIMB_MAX_LIMBS];
    bn_limb_t r[BN_LIMB_MAX_LIMBS];
    bn_limb_t one[BN_LIMB_MAX_LIMBS];
    bn_limb_t r2[BN_LIMB_MAX_LIMBS + 1];
    bn_limb_t bm[BN_LIMB_MAX_LIMBS];
    uint32_t n0inv;
    int n, i, bit, top;
    int ret = 0;

    TRY {
        THROW_IF(dest == NULL || dest_size == NULL || base == NULL ||
                 exp == NULL || mod == NULL, -1);
        THROW_IF(mod_size <= 0 || mod_size > BN_LIMB_MAX_LIMBS * 4, -1);
        THROW_IF(dest_len < mod_size, -1);
        THROW_IF(base_size < 0 || base_size > mod_size ||
                 exp_size < 0 || exp_size > BN_LIMB_MAX_LIMBS * 4, -1);

        n = (mod_size + 3) / 4;
        THROW_IF(n > BN_LIMB_MAX_LIMBS, -1);

        bn_limb_from_be(m, n, mod, mod_size);
        THROW_IF((m[0] & 1) == 0, -1);              /* Montgomery 要求奇数模 */

        bn_limb_from_be(b, n, base, base_size);
        THROW_IF(bn_limb_cmp(b, m, n) >= 0, -1);    /* 要求 base < mod */

        EXEC(bn_limb_mont_r2(r2, n, m));

        n0inv = bn_limb_mont_n0inv(m[0]);
        bn_limb_mont_mul(bm, b, r2, m, n0inv, n);   /* base * R mod m */
        bn_limb_zero(one, n);
        one[0] = 1;
        bn_limb_mont_mul(r, one, r2, m, n0inv, n);  /* 1 * R mod m */

        /* 从最高有效位开始平方-乘 */
        top = -1;
        for (i = exp_size * 8 - 1; i >= 0; i--) {
            if ((exp[exp_size - 1 - (i >> 3)] >> (i & 7)) & 1) {
                top = i;
                break;
            }
        }
        for (bit = top; bit >= 0; bit--) {
            bn_limb_mont_mul(r, r, r, m, n0inv, n);
            if ((exp[exp_size - 1 - (bit >> 3)] >> (bit & 7)) & 1) {
                bn_limb_mont_mul(r, r, bm, m, n0inv, n);
            }
        }

        bn_limb_zero(one, n);
        one[0] = 1;
        bn_limb_mont_mul(r, r, one, m, n0inv, n);   /* 回到普通表示 */

        bn_limb_to_be(dest, mod_size, r, n);
        *dest_size = mod_size;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_mod_exp failed, mod_size:%d base_size:%d exp_size:%d",
                mod_size, base_size, exp_size);
    }

    return ret;
}

/*
 * 取模：dest = a mod mod（大端字节串接口）。
 *
 * 实现：逐位长除（shift-subtract）。
 *   r 初值 0；从 a 的最高位开始，每步 r = (r << 1) | bit(a, i)，
 *   若 r >= mod 则 r -= mod。r 始终 < mod，因此 r 只需 n+1 个 limb
 *   （第一个 limb 为进位的临时位）。
 *
 * 特点：与模数奇偶无关（不依赖 Montgomery），实现简单、易验证；
 * 复杂度 O(bits(a) * limbs(mod))，适合配置/签名校验等非热点路径。
 * 返回 1=成功，负值=失败。
 */
int bn_mod(uint8_t *dest, int dest_len, int *dest_size,
           uint8_t *a, int a_size,
           uint8_t *mod, int mod_size)
{
    bn_limb_t m[BN_LIMB_MAX_LIMBS + 1];
    bn_limb_t r[BN_LIMB_MAX_LIMBS + 1];
    bn_limb_t av[BN_LIMB_MAX_LIMBS];
    uint64_t carry, v;
    int n, na, i, bit, top;
    int ret = 0;

    TRY {
        THROW_IF(dest == NULL || dest_size == NULL || a == NULL || mod == NULL, -1);
        THROW_IF(mod_size <= 0 || mod_size > BN_LIMB_MAX_LIMBS * 4, -1);
        THROW_IF(a_size < 0 || a_size > BN_LIMB_MAX_LIMBS * 4, -1);
        THROW_IF(dest_len < mod_size, -1);

        n = (mod_size + 3) / 4;
        na = (a_size + 3) / 4;
        THROW_IF(n > BN_LIMB_MAX_LIMBS || na > BN_LIMB_MAX_LIMBS, -1);

        bn_limb_from_be(m, n, mod, mod_size);
        THROW_IF(bn_limb_is_zero(m, n), -1);        /* 模数不能为 0 */
        bn_limb_zero(m + n, 1);                     /* 比较/相减时的高位占位 */

        bn_limb_from_be(av, na, a, a_size);
        bn_limb_zero(r, n + 1);

        top = bn_limb_bit_length(av, na);
        for (bit = top - 1; bit >= 0; bit--) {
            /* r = (r << 1) | bit */
            carry = (uint64_t)bn_limb_bit(av, na, bit);
            for (i = 0; i <= n; i++) {
                v = ((uint64_t)r[i] << 1) | carry;
                r[i] = (bn_limb_t)v;
                carry = v >> 32;
            }

            if (bn_limb_cmp(r, m, n + 1) >= 0) {
                bn_limb_sub(r, r, m, n + 1);
            }
        }

        bn_limb_to_be(dest, mod_size, r, n);
        *dest_size = mod_size;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "bn_mod failed, a_size:%d mod_size:%d", a_size, mod_size);
    }

    return ret;
}

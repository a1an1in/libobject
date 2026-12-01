/**
 * @file SkcipherModeCtr.c
 * @Synopsis  AES-CTR 模式（NIST SP 800-38A），按 SkcipherMode 范式接入
 *
 * 说明：
 *   - 用法与 CBC/ECB 一致：set_algo("Ctr(Aes)") -> set_key -> set_iv -> encrypt/decrypt；
 *   - CTR 是流式模式：**无需填充**，且多次调用共享计数器状态（连续调用等价于一次调用）；
 *   - 计数器为 16 字节大端自增，保存在 sub_algo->iv 中（set_iv 重置）；
 *   - SSH 传输层每个报文都是块大小整数倍，因此要求 in_len % block_size == 0。
 */
#include <libobject/crypto/SkcipherModeCtr.h>
#include <libobject/crypto/Skcipher.h>

typedef int (*ctr_block_fn)(SkcipherAlgo *, const u8 *, const u32, u8 *, u32 *);

static void __ctr_inc(uint8_t *c, int block_size)
{
    int i;

    for (i = block_size - 1; i >= 0; i--) {
        c[i]++;
        if (c[i] != 0) {
            break;
        }
    }
}

static int __ctr_crypt(SkcipherAlgo *algo, const u8 *in, const u32 in_len,
                       u8 *out, u32 *out_len)
{
    SkcipherAlgo *sub_algo;
    ctr_block_fn func;
    uint8_t *ctr;
    uint8_t ks[32];
    u32 ks_len;
    int ret, i, j, block_size;

    TRY {
        THROW_IF(algo == NULL || algo->sub_algo == NULL, -1);
        THROW_IF((in == NULL || out == NULL) && in_len > 0, -1);

        sub_algo = algo->sub_algo;
        func = (ctr_block_fn)sub_algo->encrypt;
        ctr = sub_algo->iv;

        EXEC(algo->get_block_size(algo, &block_size));
        THROW_IF(block_size <= 0 || block_size > (int)sizeof(ks), -1);
        THROW_IF((in_len % (u32)block_size) != 0, -1);

        for (i = 0; i < (int)in_len; i += block_size) {
            ks_len = (u32)block_size;
            EXEC(func(sub_algo, ctr, (u32)block_size, ks, &ks_len));
            for (j = 0; j < block_size; j++) {
                out[j] = in[j] ^ ks[j];
            }
            __ctr_inc(ctr, block_size);
            in += block_size;
            out += block_size;
        }

        *out_len = in_len;
    } CATCH (ret) {
    }

    return ret;
}

static int __encrypt(SkcipherAlgo *algo, const u8 *in, const u32 in_len,
                     u8 *out, u32 *out_len)
{
    return __ctr_crypt(algo, in, in_len, out, out_len);
}

static int __decrypt(SkcipherAlgo *algo, const u8 *in, const u32 in_len,
                     u8 *out, u32 *out_len)
{
    /* CTR 加解密同构 */
    return __ctr_crypt(algo, in, in_len, out, out_len);
}

static int __set_key(SkcipherAlgo *algo, char *in_key, unsigned int key_len)
{
    SkcipherAlgo *sub_algo = algo->sub_algo;

    return TRY_EXEC(sub_algo->set_key(sub_algo, in_key, key_len));
}

static int __get_block_size(SkcipherAlgo *algo, u32 *size)
{
    SkcipherAlgo *sub_algo = algo->sub_algo;

    return TRY_EXEC(sub_algo->get_block_size(sub_algo, size));
}

static int __set_iv(SkcipherAlgo *algo, void *iv)
{
    SkcipherAlgo *sub_algo = algo->sub_algo;

    return TRY_EXEC(sub_algo->set_iv(sub_algo, iv));
}

static int __create(SkcipherModeCtr *mode, char *sub_algo_name, SkcipherAlgo *algo)
{
    allocator_t *allocator = mode->parent.parent.allocator;
    SkcipherAlgo *sub_algo;
    int ret;

    TRY {
        THROW_IF(algo == NULL || mode == NULL || sub_algo_name == NULL, -1);

        sub_algo = object_new(allocator, sub_algo_name, NULL);
        THROW_IF(sub_algo == NULL, -1);
        algo->sub_algo = sub_algo;

        algo->encrypt = __encrypt;
        algo->decrypt = __decrypt;
        algo->set_key = __set_key;
        algo->get_block_size = __get_block_size;
        algo->set_iv = __set_iv;

        dbg_str(DBG_DETAIL, "SkcipherModeCtr create");
    } CATCH (ret) {
    }

    return ret;
}

static class_info_entry_t cipher_mode_Ctr_class_info[] = {
    Init_Obj___Entry(0, SkcipherMode, parent),
    Init_Nfunc_Entry(1, SkcipherModeCtr, construct, NULL),
    Init_Nfunc_Entry(2, SkcipherModeCtr, deconstruct, NULL),
    Init_Vfunc_Entry(3, SkcipherModeCtr, create, __create),
    Init_End___Entry(4, SkcipherModeCtr),
};
REGISTER_CLASS(Ctr, cipher_mode_Ctr_class_info);

/**
 * @file Digest_Sha512.c
 * @Synopsis  SHA-512 摘要类（Digest 框架实现）
 * @author alan lin
 * @version
 */
#include <string.h>
#include <libobject/encoding/Digest_Sha512.h>
#include "sha512.h"

static int __construct(Digest_Sha512 *digest, char *init_str)
{
    allocator_t *allocator = digest->parent.parent.allocator;
    digest_sha512_t *ctx;

    ctx = (digest_sha512_t *)allocator_mem_alloc(allocator, sizeof(digest_sha512_t));
    if (ctx != NULL) {
        digest->context = ctx;
    } else {
        dbg_str(DBG_ERROR, "Digest_Sha512 alloc error");
    }

    return 1;
}

static int __deconstruct(Digest_Sha512 *digest)
{
    allocator_t *allocator = digest->parent.parent.allocator;

    if (digest->context) {
        allocator_mem_free(allocator, digest->context);
    }

    return 0;
}

static int __init(Digest_Sha512 *digest)
{
    return digest_sha512_init((digest_sha512_t *)digest->context);
}

static int __update(Digest_Sha512 *digest, const void *data, unsigned int size)
{
    return digest_sha512_update((digest_sha512_t *)digest->context, data, size);
}

static int __final(Digest_Sha512 *digest, uint8_t *result, unsigned int size)
{
    uint8_t tmp[64];

    if (size < 64) return -1;
    digest_sha512_final((digest_sha512_t *)digest->context, tmp);
    memcpy(result, tmp, 64);

    return 1;
}

static class_info_entry_t digest_class_info[] = {
    Init_Obj___Entry(0, Digest, parent),
    Init_Nfunc_Entry(1, Digest_Sha512, construct, __construct),
    Init_Nfunc_Entry(2, Digest_Sha512, deconstruct, __deconstruct),
    Init_Vfunc_Entry(3, Digest_Sha512, get, NULL),
    Init_Vfunc_Entry(4, Digest_Sha512, set, NULL),
    Init_Vfunc_Entry(5, Digest_Sha512, init, __init),
    Init_Vfunc_Entry(6, Digest_Sha512, update, __update),
    Init_Vfunc_Entry(7, Digest_Sha512, final, __final),
    Init_End___Entry(8, Digest_Sha512),
};
REGISTER_CLASS(Digest_Sha512, digest_class_info);

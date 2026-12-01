/**
 * @file Digest_Sha256.c
 * @Synopsis  SHA-256 摘要类（Digest 框架实现）
 * @author alan lin
 * @version
 */
#include <string.h>
#include <libobject/encoding/Digest_Sha256.h>
#include "sha256.h"

static int __construct(Digest_Sha256 *digest, char *init_str)
{
    allocator_t *allocator = digest->parent.parent.allocator;
    digest_sha256_t *ctx;

    ctx = (digest_sha256_t *)allocator_mem_alloc(allocator, sizeof(digest_sha256_t));
    if (ctx != NULL) {
        digest->context = ctx;
    } else {
        dbg_str(DBG_ERROR, "Digest_Sha256 alloc error");
    }

    return 1;
}

static int __deconstruct(Digest_Sha256 *digest)
{
    allocator_t *allocator = digest->parent.parent.allocator;

    if (digest->context) {
        allocator_mem_free(allocator, digest->context);
    }

    return 0;
}

static int __init(Digest_Sha256 *digest)
{
    return digest_sha256_init((digest_sha256_t *)digest->context);
}

static int __update(Digest_Sha256 *digest, const void *data, unsigned int size)
{
    return digest_sha256_update((digest_sha256_t *)digest->context, data, size);
}

static int __final(Digest_Sha256 *digest, uint8_t *result, unsigned int size)
{
    uint8_t tmp[32];

    if (size < 32) return -1;
    digest_sha256_final((digest_sha256_t *)digest->context, tmp);
    memcpy(result, tmp, 32);

    return 1;
}

static class_info_entry_t digest_class_info[] = {
    Init_Obj___Entry(0, Digest, parent),
    Init_Nfunc_Entry(1, Digest_Sha256, construct, __construct),
    Init_Nfunc_Entry(2, Digest_Sha256, deconstruct, __deconstruct),
    Init_Vfunc_Entry(3, Digest_Sha256, get, NULL),
    Init_Vfunc_Entry(4, Digest_Sha256, set, NULL),
    Init_Vfunc_Entry(5, Digest_Sha256, init, __init),
    Init_Vfunc_Entry(6, Digest_Sha256, update, __update),
    Init_Vfunc_Entry(7, Digest_Sha256, final, __final),
    Init_End___Entry(8, Digest_Sha256),
};
REGISTER_CLASS(Digest_Sha256, digest_class_info);

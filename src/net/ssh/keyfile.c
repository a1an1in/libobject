/**
 * @file keyfile.c
 * @Synopsis  OpenSSH 私钥文件解析（首版：未加密 Ed25519）
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_keyfile.h>
#include <libobject/encoding/base64.h>

#define OPENSSH_MAGIC "openssh-key-v1\0"
#define OPENSSH_MAGIC_LEN 15
#define KEYFILE_MAX_SIZE (64 * 1024)

static uint32_t __get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int __read_u32(const uint8_t *in, int in_len, int *off, uint32_t *v)
{
    if (*off + 4 > in_len) {
        return -1;
    }
    *v = __get_u32(in + *off);
    *off += 4;

    return 1;
}

static int __read_string(const uint8_t *in, int in_len, int *off,
                         const uint8_t **s, int *s_len)
{
    uint32_t len;

    if (*off + 4 > in_len) {
        return -1;
    }
    len = __get_u32(in + *off);
    *off += 4;
    if ((uint32_t)(in_len - *off) < len) {
        return -1;
    }
    *s = in + *off;
    *s_len = (int)len;
    *off += (int)len;

    return 1;
}

static int __is_space(int c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static int __load_file(const char *path, uint8_t **out, int *out_len)
{
    FILE *fp = NULL;
    long size;
    uint8_t *buf = NULL;
    int ret = 0;

    TRY {
        THROW_IF(path == NULL || out == NULL || out_len == NULL, -1);

        fp = fopen(path, "rb");
        THROW_IF(fp == NULL, -1);
        THROW_IF(fseek(fp, 0, SEEK_END) != 0, -1);
        size = ftell(fp);
        THROW_IF(size <= 0 || size > KEYFILE_MAX_SIZE, -1);
        THROW_IF(fseek(fp, 0, SEEK_SET) != 0, -1);

        buf = malloc((size_t)size + 1);
        THROW_IF(buf == NULL, -1);
        THROW_IF(fread(buf, 1, (size_t)size, fp) != (size_t)size, -1);
        buf[size] = '\0';

        *out = buf;
        *out_len = (int)size;
        buf = NULL;
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh keyfile: read '%s' failed", path);
    } FINALLY {
        if (fp != NULL) {
            fclose(fp);
        }
        free(buf);
    }

    return ret;
}

int ssh_keyfile_load(const char *path, ssh_private_key_t *key)
{
    uint8_t *file = NULL;
    int file_len = 0;
    char *begin, *end;
    uint8_t *b64 = NULL, *blob = NULL;
    int b64_len = 0, blob_len = 0;
    int off = 0, ret = 0;

    TRY {
        THROW_IF(path == NULL || key == NULL, -1);
        memset(key, 0, sizeof(*key));

        EXEC(__load_file(path, &file, &file_len));

        begin = strstr((char *)file, "-----BEGIN OPENSSH PRIVATE KEY-----");
        THROW_IF(begin == NULL, -1);
        begin += strlen("-----BEGIN OPENSSH PRIVATE KEY-----");
        end = strstr(begin, "-----END OPENSSH PRIVATE KEY-----");
        THROW_IF(end == NULL || end <= begin, -1);

        b64 = malloc((size_t)(end - begin) + 1);
        THROW_IF(b64 == NULL, -1);
        while (begin < end) {
            if (!__is_space((unsigned char)*begin)) {
                b64[b64_len++] = (uint8_t)*begin;
            }
            begin++;
        }
        b64[b64_len] = '\0';

        blob = malloc((size_t)b64_len + 8);
        THROW_IF(blob == NULL, -1);
        blob_len = b64_len;
        EXEC(base64_decode(b64, b64_len, blob, &blob_len));

        THROW_IF(blob_len < OPENSSH_MAGIC_LEN, -1);
        THROW_IF(memcmp(blob, OPENSSH_MAGIC, OPENSSH_MAGIC_LEN) != 0, -1);
        off = OPENSSH_MAGIC_LEN;

        {
            const uint8_t *s = NULL;
            int s_len = 0;
            uint32_t nkeys = 0;

            /* ciphername / kdfname / kdfoptions */
            EXEC(__read_string(blob, blob_len, &off, &s, &s_len));
            THROW_IF(s_len != 4 || memcmp(s, "none", 4) != 0, -1);
            EXEC(__read_string(blob, blob_len, &off, &s, &s_len));
            THROW_IF(s_len != 4 || memcmp(s, "none", 4) != 0, -1);
            EXEC(__read_string(blob, blob_len, &off, &s, &s_len));

            EXEC(__read_u32(blob, blob_len, &off, &nkeys));
            THROW_IF(nkeys != 1, -1);

            /* 公钥 blob（可直接用于 publickey 认证） */
            EXEC(__read_string(blob, blob_len, &off, &s, &s_len));
            THROW_IF(s_len <= 0 || s_len > (int)sizeof(key->pub_blob), -1);
            memcpy(key->pub_blob, s, (size_t)s_len);
            key->pub_blob_len = s_len;

            /* 私钥段 */
            EXEC(__read_string(blob, blob_len, &off, &s, &s_len));
            {
                const uint8_t *priv = s;
                int priv_len = s_len;
                int poff = 0;
                uint32_t check1 = 0, check2 = 0;
                const uint8_t *kt = NULL, *pk = NULL, *sk = NULL;
                int kt_len = 0, pk_len = 0, sk_len = 0;

                EXEC(__read_u32(priv, priv_len, &poff, &check1));
                EXEC(__read_u32(priv, priv_len, &poff, &check2));
                THROW_IF(check1 != check2, -1);

                EXEC(__read_string(priv, priv_len, &poff, &kt, &kt_len));
                THROW_IF(kt_len != 11 || memcmp(kt, "ssh-ed25519", 11) != 0, -1);

                EXEC(__read_string(priv, priv_len, &poff, &pk, &pk_len));
                THROW_IF(pk_len != 32, -1);
                EXEC(__read_string(priv, priv_len, &poff, &sk, &sk_len));
                THROW_IF(sk_len != 64, -1);
                THROW_IF(memcmp(sk + 32, pk, 32) != 0, -1);

                memcpy(key->type, "ssh-ed25519", 12);
                memcpy(key->pub, pk, 32);
                key->pub_len = 32;
                memcpy(key->priv, sk, 64);
                key->priv_len = 64;
            }
        }

        /* 公钥 blob 与私钥里的 pub 必须一致 */
        {
            int poff = 0;
            const uint8_t *alg = NULL, *pk = NULL;
            int alg_len = 0, pk_len = 0;

            EXEC(__read_string(key->pub_blob, key->pub_blob_len, &poff,
                               &alg, &alg_len));
            EXEC(__read_string(key->pub_blob, key->pub_blob_len, &poff,
                               &pk, &pk_len));
            THROW_IF(alg_len != 11 || memcmp(alg, "ssh-ed25519", 11) != 0, -1);
            THROW_IF(pk_len != 32 || memcmp(pk, key->pub, 32) != 0, -1);
            THROW_IF(poff != key->pub_blob_len, -1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh keyfile: parse '%s' failed", path);
    }

    free(file);
    free(b64);
    free(blob);

    return ret;
}

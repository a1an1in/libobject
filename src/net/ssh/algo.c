/**
 * @file algo.c
 * @Synopsis  SSH name-list 算法协商
 */
#include <string.h>
#include <libobject/net/ssh/ssh_algo.h>

/* name 是否作为完整 token 出现在逗号分隔的 list 中 */
static int ssh_algo_list_has(const char *list, int list_len,
                      const char *name, int name_len)
{
    int i = 0;
    int start = 0;

    while (i < list_len) {
        start = i;

        while (i < list_len && list[i] != ',') {
            i++;
        }
        if (i - start == name_len && memcmp(list + start, name, (size_t)name_len) == 0) {
            return 1;
        }
        i++;                                   /* 跳过逗号 */
    }

    return 0;
}

int ssh_algo_choose(const char *client_list, const char *server_list,
                    char *out, int out_size)
{
    int c_len, s_len, i;
    int start, len;

    if (client_list == NULL || server_list == NULL || out == NULL || out_size <= 0) {
        return -1;
    }

    c_len = (int)strlen(client_list);
    s_len = (int)strlen(server_list);

    i = 0;
    while (i < c_len) {
        start = i;

        while (i < c_len && client_list[i] != ',') {
            i++;
        }
        len = i - start;

        if (len > 0 && ssh_algo_list_has(server_list, s_len, client_list + start, len)) {
            if (len + 1 > out_size) {
                return -1;
            }
            memcpy(out, client_list + start, (size_t)len);
            out[len] = '\0';
            return 1;
        }
        i++;                                   /* 跳过逗号 */
    }

    return 0;                                  /* 无交集 */
}

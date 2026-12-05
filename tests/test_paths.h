#ifndef __LIBOBJECT_TEST_PATHS_H__
#define __LIBOBJECT_TEST_PATHS_H__

#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* 当前测试进程实际使用的 sysroot：docker 是 linux-docker，原生是 linux */
static inline const char *test_sysroot(void)
{
    static char root[256];
    static int inited = 0;
#if (defined(WINDOWS_USER_MODE))
    const char *cands[] = {
        "./sysroot/windows/x86_64",
        NULL
    };
#elif (defined(MAC_USER_MODE))
    const char *cands[] = {
        "./sysroot/mac/x86_64",
        "./sysroot/mac",
        NULL
    };
#else
    const char *cands[] = {
        "./sysroot/linux-docker/x86_64",
        "./sysroot/linux/x86_64",
        "./sysroot/linux/aarch64",
        "./sysroot/linux/arm",
        NULL
    };
#endif
    int i;

    if (!inited) {
        root[0] = 0;
#if (!defined(WINDOWS_USER_MODE) && !defined(MAC_USER_MODE))
        /* 从 /proc/self/exe 推导，精确区分 sysroot/linux 与 linux-docker */
        {
            char exe[512];
            ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
            if (n > 0) {
                char *slash;

                exe[n] = '\0';
                slash = strrchr(exe, '/');
                if (slash != NULL) {
                    *slash = '\0';                  /* 去掉 /xtools */
                }
                slash = strrchr(exe, '/');
                if (slash != NULL && strcmp(slash + 1, "bin") == 0) {
                    *slash = '\0';                  /* 去掉 /bin */
                }
                if (access(exe, F_OK) == 0) {
                    snprintf(root, sizeof(root), "%s", exe);
                }
            }
        }
#endif
        if (root[0] == 0) {
            for (i = 0; cands[i] != NULL; i++) {
                if (access(cands[i], F_OK) == 0) {
                    snprintf(root, sizeof(root), "%s", cands[i]);
                    break;
                }
            }
        }
        if (root[0] == 0) {
            snprintf(root, sizeof(root), "%s", cands[0]);
        }
        inited = 1;
    }

    return root;
}

static inline void test_sysroot_path(char *out, int cap, const char *rel)
{
    snprintf(out, cap, "%s/%s", test_sysroot(), rel);
}

#endif

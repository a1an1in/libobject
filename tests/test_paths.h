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
        for (i = 0; cands[i] != NULL; i++) {
            if (access(cands[i], F_OK) == 0) {
                snprintf(root, sizeof(root), "%s", cands[i]);
                break;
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

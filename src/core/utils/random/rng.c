/**
 * @file rng.c
 * @Synopsis  CSPRNG（密钥材料用），平台自适应
 * @author alan lin
 * @version
 */
#include <string.h>
#include <libobject/core/utils/random/rng.h>

#if (defined(WINDOWS_USER_MODE))
#include <windows.h>

/* RtlGenRandom 即 SystemFunction036，位于 advapi32.dll */
BOOLEAN NTAPI SystemFunction036(PVOID buffer, ULONG length);
#define RTL_GEN_RANDOM SystemFunction036
#else
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#endif

int rng_bytes(uint8_t *buf, int len)
{
    int ret = 0;

    if (len == 0) {
        return 0;
    }
    if (buf == NULL || len < 0) {
        return -1;
    }

#if (defined(WINDOWS_USER_MODE))
    if (!RTL_GEN_RANDOM(buf, (ULONG)len)) {
        ret = -1;
    }
#else
    {
        int fd, got = 0;
        ssize_t n;

        fd = open("/dev/urandom", O_RDONLY);
        if (fd < 0) {
            return -1;
        }
        while (got < len) {
            n = read(fd, buf + got, (size_t)(len - got));
            if (n > 0) {
                got += (int)n;
                continue;
            }
            if (n < 0 && errno == EINTR) {
                continue;
            }
            ret = -1;
            break;
        }
        close(fd);
    }
#endif

    return ret;
}

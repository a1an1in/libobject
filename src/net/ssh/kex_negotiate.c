/**
 * @file kex_negotiate.c
 * @Synopsis  KEXINIT 算法协商（按客户端偏好顺序）
 */
#include <string.h>
#include <libobject/core/try.h>
#include <libobject/net/ssh/ssh_kex.h>
#include <libobject/net/ssh/ssh_algo.h>

#define __CHOOSE(field)                                                      \
    do {                                                                     \
        if (ssh_choose_algo(client->field, server->field,                    \
                            out->field, sizeof(out->field)) != 1) {          \
            dbg_str(DBG_ERROR, "ssh kex negotiate failed at %s", #field);    \
            THROW(-1);                                                       \
        }                                                                    \
    } while (0)

int ssh_kex_negotiate(const ssh_kexinit_t *client, const ssh_kexinit_t *server,
                      ssh_kex_negotiated_t *out)
{
    int ret = 0;

    TRY {
        THROW_IF(client == NULL || server == NULL || out == NULL, -1);
        memset(out, 0, sizeof(*out));

        __CHOOSE(kex);
        __CHOOSE(hostkey);
        __CHOOSE(enc_c2s);
        __CHOOSE(enc_s2c);
        __CHOOSE(mac_c2s);
        __CHOOSE(mac_s2c);
        __CHOOSE(comp_c2s);
        __CHOOSE(comp_s2c);
    } CATCH (ret) {
    }

    return ret;
}

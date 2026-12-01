#ifndef __LIBOBJECT_NET_SSH_BANNER_H__
#define __LIBOBJECT_NET_SSH_BANNER_H__

#include <libobject/basic_types.h>

/*
 * SSH 版本串（RFC 4253 §4.2）。
 *   ssh_banner_format：生成 "SSH-2.0-<software>\r\n"
 *   ssh_banner_parse ：跳过前置注释行，取第一行 "SSH-2.0-..." / "SSH-1.99-..."
 * 返回：解析成功返回版本串长度（不含 '\0'），数据不完整返回 0，非法返回负值。
 */

int ssh_banner_format(char *out, int cap, const char *software);

int ssh_banner_parse(const uint8_t *in, int len, char *out, int cap, int *consumed);

#endif

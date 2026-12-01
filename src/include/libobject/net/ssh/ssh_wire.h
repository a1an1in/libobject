#ifndef __LIBOBJECT_NET_SSH_WIRE_H__
#define __LIBOBJECT_NET_SSH_WIRE_H__

#include <libobject/basic_types.h>

/*
 * SSH 线格式（RFC 4251 §5）编码辅助。
 * 所有 put_* 成功返回 1；缓冲不足/参数错误返回负值。
 * off 为输入输出偏移，函数只追加。
 */

int ssh_wire_put_u32(uint8_t *out, int cap, int *off, uint32_t v);

/* string：uint32 长度 + 原始字节 */
int ssh_wire_put_string(uint8_t *out, int cap, int *off,
                        const uint8_t *s, int len);

/* 以 '\0' 结尾的 C 字符串（长度不含结尾 0） */
int ssh_wire_put_cstring(uint8_t *out, int cap, int *off, const char *s);

/* mpint：大端字节串 -> 去前导零、必要时补 0x00、加长度前缀 */
int ssh_wire_put_mpint(uint8_t *out, int cap, int *off,
                       const uint8_t *be, int len);

#endif

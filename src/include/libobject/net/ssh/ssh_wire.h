#ifndef __LIBOBJECT_NET_SSH_WIRE_H__
#define __LIBOBJECT_NET_SSH_WIRE_H__

#include <libobject/basic_types.h>

/*
 * SSH 线格式（RFC 4251 §5）读写辅助。
 *
 * 写：put_xxx(out, cap, &off, ...)
 * 读：get_xxx(in, in_len, &off, ...)
 *
 * 两者参数形状对称；成功返回 1，参数/边界错误返回负值。
 * get_string / get_mpint 为零拷贝：返回指向输入缓冲的指针，
 * 调用方需保证输入缓冲在结果使用期间有效。
 */

int ssh_wire_put_u8(uint8_t *out, int cap, int *off, uint8_t v);
int ssh_wire_put_u32(uint8_t *out, int cap, int *off, uint32_t v);

/* string：uint32 长度 + 原始字节 */
int ssh_wire_put_string(uint8_t *out, int cap, int *off,
                        const uint8_t *s, int len);

/* 以 '\0' 结尾的 C 字符串（长度不含结尾 0） */
int ssh_wire_put_cstring(uint8_t *out, int cap, int *off, const char *s);

/* mpint：大端字节串 -> 去前导零、必要时补 0x00、加长度前缀 */
int ssh_wire_put_mpint(uint8_t *out, int cap, int *off,
                       const uint8_t *be, int len);

int ssh_wire_get_u8(const uint8_t *in, int in_len, int *off, uint8_t *v);
int ssh_wire_get_u32(const uint8_t *in, int in_len, int *off, uint32_t *v);

/* 零拷贝：*s 指向输入缓冲内部 */
int ssh_wire_get_string(const uint8_t *in, int in_len, int *off,
                         const uint8_t **s, int *s_len);

/* 读取并拷贝为 C 字符串；拒绝内嵌 NUL（适用于 name-list / 算法名） */
int ssh_wire_get_cstring(const uint8_t *in, int in_len, int *off,
                          char *out, int cap);

/* 正数 mpint：去掉前导 0，零拷贝返回大端字节串 */
int ssh_wire_get_mpint(const uint8_t *in, int in_len, int *off,
                        const uint8_t **s, int *s_len);

#endif

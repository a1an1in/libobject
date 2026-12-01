#ifndef __LIBOBJECT_ENCODING_HEX_H__
#define __LIBOBJECT_ENCODING_HEX_H__

#include <libobject/basic_types.h>

/*
 * 十六进制编解码（通用工具）。
 *
 * hex_decode：字符串 -> 二进制；要求偶数长度、字符在 [0-9a-fA-F]；
 *             返回写入字节数，失败返回 -1。
 * hex_encode：二进制 -> 小写十六进制字符串（含结尾 '\0'）；
 *             返回字符串长度（不含 '\0'），缓冲不足/参数错误返回 -1。
 */

int hex_decode(const char *hex, uint8_t *out, int out_size);
int hex_encode(const uint8_t *in, int in_len, char *out, int out_size);

#endif

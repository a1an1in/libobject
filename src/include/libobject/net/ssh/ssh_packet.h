#ifndef __LIBOBJECT_NET_SSH_PACKET_H__
#define __LIBOBJECT_NET_SSH_PACKET_H__

#include <libobject/basic_types.h>

/*
 * SSH 二进制报文（RFC 4253 §6），加密前的编解码。
 *
 * 线上格式：
 *   uint32 packet_length          // 不含本字段
 *   byte   padding_length         // [4, 255]
 *   byte   payload[..]            // 首字节为 SSH_MSG_*
 *   byte   random_padding[..]
 * 约束：(4 + packet_length) 必须是块大小（明文阶段为 8）的整数倍。
 *
 * 说明：本层只处理明文（banner/KEXINIT 阶段）；加密管线在 Transport 层。
 */

#define SSH_PACKET_MAX 65536           /* 单报文上限（含 4 字节长度字段） */
#define SSH_PACKET_BLOCK 8             /* 明文阶段块大小 */

/* 编码：out 需能容纳 4 + 1 + 1 + body_len + padding（最多 +12 字节） */
int ssh_packet_encode(uint8_t *out, int out_cap, int *out_len,
                      uint8_t msg_type, const uint8_t *body, int body_len);

/* 指定块大小编码：加密阶段 cipher block 为 16，明文阶段为 8 */
int ssh_packet_encode_ex(uint8_t *out, int out_cap, int *out_len,
                         uint8_t msg_type, const uint8_t *body, int body_len,
                         int block_size);

/* 解码：成功返回 1，*consumed = 4 + packet_length；数据不完整返回 -1 */
int ssh_packet_decode(const uint8_t *in, int in_len, int *consumed,
                      uint8_t *msg_type, uint8_t *body, int body_cap,
                      int *body_len);

#endif

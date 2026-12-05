/**
 * @file test_ssh_packet.c
 * @Synopsis  SSH 报文编解码测试（RFC 4253 §6）
 */
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/mockery/mockery.h>
#include <libobject/net/ssh/ssh_packet.h>
#include "../test_log.h"

static int packet_roundtrip(int body_len)
{
    uint8_t body[2048];
    uint8_t out[2100];
    uint8_t body_out[2048];
    uint8_t msg_type = 0;
    int out_len = 0, consumed = 0, body_out_len = 0;
    int i, ret = 0;

    TRY {
        for (i = 0; i < body_len; i++) {
            body[i] = (uint8_t)(i * 7 + 1);
        }

        EXEC(ssh_packet_encode(out, sizeof(out), &out_len, 20, body, body_len));
        THROW_IF(out_len % SSH_PACKET_BLOCK != 0, -1);

        {
            int pad = out[4];
            THROW_IF(pad < 4 || pad > 255, -1);
        }

        EXEC(ssh_packet_decode(out, out_len, &consumed,
                               &msg_type, body_out, sizeof(body_out), &body_out_len));
        THROW_IF(msg_type != 20, -1);
        THROW_IF(body_out_len != body_len, -1);
        THROW_IF(consumed != out_len, -1);
        THROW_IF(body_len > 0 && memcmp(body, body_out, (size_t)body_len) != 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "packet roundtrip failed, body_len:%d", body_len);
    }

    return ret;
}

static int test_ssh_packet_roundtrip(TEST_ENTRY *entry, void *argc, void *argv)
{
    static const int lens[] = { 0, 1, 2, 7, 8, 9, 63, 64, 100, 1000, 2000 };
    unsigned int i;
    int ret = 0;

    TRY {
        for (i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
            EXEC(ret = packet_roundtrip(lens[i]));
        }
    } CATCH (ret) {
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_packet_roundtrip);

static int test_ssh_packet_negative(TEST_ENTRY *entry, void *argc, void *argv)
{
    uint8_t body[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint8_t out[64];
    uint8_t msg_type;
    uint8_t body_out[64];
    int out_len = 0, consumed = 0, body_out_len = 0;
    int ret;

    TRY {
        test_log_disable_errors();
        EXEC(ssh_packet_encode(out, sizeof(out), &out_len, 20, body, 8));

        /* 数据不完整 */
        THROW_IF(ssh_packet_decode(out, out_len - 1, &consumed, &msg_type,
                                   body_out, sizeof(body_out), &body_out_len) > 0, -1);

        /* padding_length 非法（< 4） */
        out[4] = 3;
        THROW_IF(ssh_packet_decode(out, out_len, &consumed, &msg_type,
                                   body_out, sizeof(body_out), &body_out_len) > 0, -1);

        /* 输出缓冲不足 */
        EXEC(ssh_packet_encode(out, sizeof(out), &out_len, 20, body, 8));
        THROW_IF(ssh_packet_decode(out, out_len, &consumed, &msg_type,
                                   body_out, 4, &body_out_len) > 0, -1);

        /* 编码缓冲不足 */
        THROW_IF(ssh_packet_encode(out, 8, &out_len, 20, body, 8) > 0, -1);
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "packet negative case failed");
    } FINALLY {
        test_log_enable_errors();
    }

    return ret;
}
REGISTER_TEST_FUNC(test_ssh_packet_negative);

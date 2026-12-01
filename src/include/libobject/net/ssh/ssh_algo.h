#ifndef __LIBOBJECT_NET_SSH_ALGO_H__
#define __LIBOBJECT_NET_SSH_ALGO_H__

#include <libobject/basic_types.h>

/*
 * SSH 算法名列表协商（RFC 4253 §7.1）。
 * name-list 为逗号分隔的算法名，无空格；协商结果为客户端列表中
 * 第一个同时出现在服务端列表中的名字。
 */

/* 成功返回 1（out 写入算法名）；无交集返回 0；参数/缓冲错误返回负值 */
int ssh_choose_algo(const char *client_list, const char *server_list,
                    char *out, int out_size);

#endif

/**
 * @file Response.c
 * @Synopsis  
 * @author alan lin
 * @version 
 * @date 2019-01-01
 */
/* Copyright (c) 2015-2020 alan lin <a1an1in@sina.com>
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 * notice, this list of conditions and the following disclaimer in the
 * documentation and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 * derived from this software without specific prior written permission.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 * 
 */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/core/try.h>
#include <libobject/core/utils/timeval/timeval.h>
#include <libobject/core/Rbtree_Map.h>
#include <libobject/core/String.h>
#include <libobject/net/http/Response.h>

static char *__trim(char *str)
{
    char *p = str;
    char *p1;

    if (p) {
        p1 = p + strlen(str) - 1;
        while (*p && isspace(*p)) p++;
        while (p1 > p && isspace(*p1)) *p1-- = '\0';
    }

    return p;
}

static int __construct(Response *response, char *init_str)
{
    allocator_t *allocator = response->obj.allocator;
    Map *map;

    response->chain  = object_new(allocator, "Object_Chain", NULL);
    response->buffer = object_new(allocator, "Ring_Buffer", NULL);
    response->body   = object_new(allocator, "Buffer", NULL);

    response->status_code = 0;

    map = object_new(allocator, "RBTree_Map", NULL);
    if (map != NULL) {
        response->headers = map;
    }
    map->set_cmp_func(map, string_key_cmp_func);
    response->writable_flag = 1;
    response->file_bytes_written = 0;
    response->is_head = 0;

    return 0;
}

static int __deconstrcut(Response *response)
{
    if (response->file) {
        fclose(response->file);
    }
    object_destroy(response->chain);
    object_destroy(response->buffer);
    object_destroy(response->headers);
    object_destroy(response->body);

    return 0;
}

static int __set_status_code(Response *response, int status_code)
{
    response->status_code = status_code;

    return 0;
}

static int __get_status_code(Response *response)
{
    return response->status_code;
}

static int __set_body(Response *response, void *content, int content_len)
{
    Buffer *body;
    int ret = 0;

    body = response->body;

    body->set_capacity(body, content_len);
    ret = body->write(body, content, content_len);
    if (ret < 0) {
        return ret;
    }
    response->content_len = content_len;

    return 1;
}

static int __set_fmt_body(Response *response, int max_len, char *fmt, ...)
{
    allocator_t *allocator = response->obj.allocator;
    int ret = 0;
    va_list ap;
    char *buf_addr;
    Buffer *body;

    body = response->body;
    buf_addr = allocator_mem_alloc(allocator, max_len);
    if (buf_addr == NULL) {
        return -1;
    }
    memset(buf_addr, 0, max_len);

    va_start(ap, fmt);
    ret = vsnprintf(buf_addr, max_len, fmt, ap);
    va_end(ap);
    if (ret <= 0) {
        dbg_str(DBG_ERROR, "run at here");
        goto end;
    } else if (ret > max_len) {
        ret = -1;
        dbg_str(DBG_ERROR, "max_len par is too small!");
        goto end;
    }

    ret = body->write(body, buf_addr, strlen(buf_addr));
    if (ret <= 0) {
        dbg_str(DBG_ERROR, "run at here");
        goto end;
    }

    response->content_len += ret;

end:
    allocator_mem_free(allocator, buf_addr);

    return ret;
}

static char * __get_body(Response *response)
{
    return response->body->addr;
}

static int __set_header(Response *response, void *key, void *value)
{
    Object_Chain *chain = response->chain;
    String *k, *v;

    k = chain->new(chain, "String", key);
    v = chain->new(chain, "String", value);

    return response->headers->add(response->headers, 
                                  k->get_cstr(k), v->get_cstr(v));
}

static int __read_body(Response *response)
{
    Map *headers = response->headers;
    Ring_Buffer *rb = response->buffer;
    char *content_len_str;
    Buffer *body;
    int ret = 0, content_len, rb_len;

    response->status = STATUS_READ_BODY;
    content_len = response->content_len;

    rb_len = rb->get_len(rb);
    if (rb_len < 0) {
        ret = 0;
        goto end;
    }

    body = response->body;
    rb->read_to_buffer(rb, body, rb_len);

    if (body->get_len(body) == content_len) {
        ret = 1;
    } else {
        ret = 0;
    }

    dbg_str(NET_DETAIL, "body wrote len = %d, body capacity=%d, "
            "content_len =%d, want to wrote len=%d",
            body->get_len(body), body->capacity, content_len, rb_len);

end:
    return ret;
}

static int __read_headers(Response *response)
{
    Ring_Buffer *buffer = response->buffer;
    Object_Chain *chain = response->chain;
    Map *headers = response->headers;
    String *str;
    int len, cnt = 0, ret = 0;
    char *key, *value;

    dbg_str(NET_SUC, "read headers");
    response->status = STATUS_READ_HEADERS;
    str = chain->new(chain, "String", NULL);

    while (1) {
        len = buffer->get_needle_offset(buffer, "\r\n", 2);
        if (len < 0) {
            ret = -1;
            break;
        }

        if (str == NULL) break;
        str->reset(str);
        buffer->read_to_string(buffer, str, len + 2);

        if (str->equal(str, "\r\n") == 1) {
            ret = __read_body(response);
            break;
        }

        str->replace(str, "\r\n", "", -1);

        cnt = str->split(str, ":", 1);
        if (cnt != 2) {
            dbg_str(NET_ERROR, "response header format error");
            dbg_str(NET_ERROR, "header:%s", str->get_cstr(str));
            dbg_str(NET_ERROR, "split cnt=%d", cnt);
            ret = -1;
            break;
        } else if (cnt == 2) {
            key   = str->get_splited_cstr(str, 0);
            value = str->get_splited_cstr(str, 1);
            key   = __trim(key);
            value = __trim(value);
            dbg_str(NET_VIP, "key:%s, value:%s", key, value);

            response->set_header(response, key, value);
            if (strcmp(key, "Content-Length") == 0) {
                response->content_len = atoi(value);
                response->body->set_capacity(response->body, response->content_len);
            }
        }
    }

    return ret;
}

static int __read_start_line(Response *response)
{
    Ring_Buffer *buffer = response->buffer;
    Object_Chain *chain = response->chain;
    String *str = NULL;
    int len, cnt;
    char *version, *status, *description;

    response->status = STATUS_READ_START_LINE;

    len = buffer->get_needle_offset(buffer, "\r\n", 2);
    if (len < 0) {
        return -1;
    }

    str = chain->new(chain, "String", NULL);
    if (str == NULL) {
        return -1;
    }

    buffer->read_to_string(buffer, str, len + 2);

    str->replace(str, "\r\n", "", -1);
    dbg_str(DBG_VIP, "start line:%s", STR2A(str));

    cnt = str->split(str, " ", 2);
    if (cnt != 3) {
        dbg_str(NET_ERROR, "response start line format error");
        dbg_str(NET_ERROR, "split cnt=%d", cnt);
        return -1;
    } else {
        version     = str->get_splited_cstr(str, 0);
        status      = str->get_splited_cstr(str, 1);
        description = str->get_splited_cstr(str, 2);

        status = __trim(status);
        response->status_code = atoi(status);

        dbg_str(DBG_VIP, "version:%s, status:%d, description:%s",
                version, response->status_code, description);

        return __read_headers(response);
    }
}

static int __read(Response *response)
{
    int ret = 0;

    switch (response->status) {
        case STATUS_INIT:
            ret = __read_start_line(response);
            break;
        case STATUS_READ_START_LINE:
            ret = __read_start_line(response);
            break;
        case STATUS_READ_HEADERS:
            ret = __read_headers(response);
            break;
        case STATUS_READ_BODY:
            ret = __read_body(response);
            break;
        default:
            break;
    }

    return ret;
}


//need optimize....
static int __write_body(Response *response)
{
    int len, send_len = 0;
    int ret, retry_count = 0;
    Socket *socket;

    socket = response->socket;
    while (send_len < response->content_len) {
        len = response->content_len - send_len; 
        len = len > 2048 ? 2048 : len;
        ret = socket->send(socket, response->body->addr + send_len , len, 0);
        if (ret == -1) {
            /* 非阻塞发送缓冲区暂时满，可短暂重试；连接断开等错误不能退出进程 */
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                if (++retry_count > 5000) {
                    dbg_str(DBG_WARN, "http write body timeout, fd:%d, sent %d/%d",
                            socket->fd, send_len, response->content_len);
                    return -1;
                }
                dbg_str(DBG_DETAIL, "http write body busy, retry");
                usleep(1000);
                continue;
            }
            dbg_str(DBG_WARN, "http write body error, fd:%d, errno:%d (%s), sent %d/%d",
                    socket->fd, errno, strerror(errno), send_len, response->content_len);
            return -1;
        } else if (ret <= 0) {
            dbg_str(DBG_WARN, "http write body connection closed, fd:%d, ret:%d, sent %d/%d",
                    socket->fd, ret, send_len, response->content_len);
            return -1;
        }
        retry_count = 0;
        send_len += ret;
    }

    return 0;
}

//Abandoned func
static int __write_file(Response *response)
{
    char buf[2048];
    int ret, cnt = 0, len, try_count = 0;
    Socket *socket;

    socket = response->socket;
    while (!feof(response->file)) {
        len = fread(buf, 1, sizeof(buf), response->file);
        
        int bytes_sent_from_buf = 0;
        while (bytes_sent_from_buf < len) {
            if (try_count > 50) {
                dbg_str(DBG_ERROR, "http write file error, max retries exceeded, sent %d/%d from buffer",
                        bytes_sent_from_buf, len);
                return -1;
            }
            
            // 发送剩余的数据
            int bytes_to_send = len - bytes_sent_from_buf;
            ret = socket->send(socket, buf + bytes_sent_from_buf, bytes_to_send, 0);
            if (ret == -1) {
                dbg_str(DBG_WARN, "socket->send returned -1, errno=%d (%s), try_count=%d",
                        errno, strerror(errno), try_count);
                try_count++;
                usleep(1000000); // 50ms delay before retry
                continue;
            } else if (ret == 0) {
                // 连接关闭
                dbg_str(DBG_ERROR, "connection closed by peer, sent %d total bytes", cnt);
                return -1;
            } else if (ret < 0) {
                dbg_str(DBG_ERROR, "socket->send returned %d, error: %s", ret, strerror(errno));
                return -1;
            }

            // 成功发送了一些数据
            bytes_sent_from_buf += ret;
            cnt += ret;
            try_count = 0;
            
            // 每发送64KB记录一次进度
            if (cnt % 65536 == 0) {
                dbg_str(DBG_VIP, "write file progress: %d/%d bytes (%.1f%%)",
                        cnt, response->content_len,
                        (float)cnt * 100.0 / response->content_len);
            }
        }
    }

    dbg_str(DBG_VIP, "write file, file len=%d, cnt=%d", response->content_len, cnt);

    return 1;
}

static int __write_headers(Response *response)
{
    Ring_Buffer *b = response->buffer;
    Map *headers = response->headers;
    void *key, *value;
    Iterator *cur, *end;
    int len;
    char buffer[2048];
    int ret;
    Socket *socket;

    socket = response->socket;
    b->printf(b, "%s %d %s\r\n", "HTTP/1.1", response->status_code, "n/a");

    cur = headers->begin(headers);
    end = headers->end(headers);
    for (; !end->equal(end, cur); cur->next(cur)) {
        key = cur->get_kpointer(cur);
        value = cur->get_vpointer(cur);
        b->printf(b, "%s: %s\r\n", key, value);
    }

    /* 总是发 Content-Length(包括 0): 空响应若缺少该头, 客户端只能靠
     * 连接关闭判断 end of body, 而 Windows 上不会被主动 close, curl/popen
     * 会一直等到超时 */
    b->printf(b, "Content-Length: %d\r\n", response->content_len);
    b->printf(b, "\r\n");

    len = b->get_len(b);
    b->read(b, buffer, len);

    socket->send(socket, buffer, len, 0);

    return 0;
}

static int __write(Response *response)
{
    int ret;

    TRY {
        EXEC(__write_headers(response));

        if (response->is_head) {
            /* HEAD: 只发实体元数据头(Content-Length 照常), 不发送任何实体;
             * 文件响应也不进入异步写流程, 关掉句柄以复用普通释放路径 */
            if (response->file != NULL) {
                fclose(response->file);
                response->file = NULL;
            }
        } else if (response->file != NULL) {
            /* For file writing, we only write headers here.
             * The actual file content will be written asynchronously
             * in __http_work_for_write_callback.
             */
            response->file_bytes_written = 0;
            ret = 0; /* Indicate that writing is not complete yet */
        } else if (response->content_len != 0) {
            EXEC(__write_body(response));
        }
    } CATCH (ret) {}

    return ret;
}

static class_info_entry_t response_class_info[] = {
    Init_Obj___Entry(0 , Obj, obj),
    Init_Nfunc_Entry(1 , Response, construct, __construct),
    Init_Nfunc_Entry(2 , Response, deconstruct, __deconstrcut),
    Init_Vfunc_Entry(3 , Response, read, __read),
    Init_Vfunc_Entry(4 , Response, set_status_code, __set_status_code),
    Init_Vfunc_Entry(5 , Response, get_status_code, __get_status_code),
    Init_Vfunc_Entry(6 , Response, set_body, __set_body),
    Init_Vfunc_Entry(7 , Response, set_fmt_body, __set_fmt_body),
    Init_Vfunc_Entry(8 , Response, get_body, __get_body),
    Init_Vfunc_Entry(9 , Response, set_header, __set_header),
    Init_Vfunc_Entry(10, Response, write, __write),
    Init_End___Entry(11, Response),
};
REGISTER_CLASS(Response, response_class_info);

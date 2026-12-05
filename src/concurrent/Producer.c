/**
 * @file producer.c
 * @synopsis 
 * @author a1an1in@sina.com
 * @version 
 * @date 2017-09-24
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
#include <unistd.h>
#include <libobject/core/utils/config.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/core/utils/timeval/timeval.h>
#include <libobject/core/utils/registry/registry.h>
#include <libobject/core/Linked_List.h>
#include <libobject/core/utils/sync_lock.h>
#include <libobject/concurrent/Producer.h>
#include <libobject/concurrent/worker_api.h>

Producer *global_default_producer;

static int __construct(Producer *producer, char *init_str)
{
	Obj *obj = (Obj *)producer;
    allocator_t *allocator = obj->allocator;

    dbg_str(CONCURRENT_DETAIL, "producer construct, producer addr:%p", producer);
    producer->workers = OBJECT_NEW(allocator, Linked_List, NULL);
    /*
     * worker 链表会被多个线程访问: 主线程增删 worker,
     * 事件线程销毁 worker 时也会从这里摘掉, 所以要加锁
     * (链表默认的 lock_type 是 0, 等于没加锁)
     */
    {
        int lock_type = PTHREAD_MUTEX_LOCK;
        Linked_List *workers = (Linked_List *)producer->workers;

        if (llist_set(workers->llist, "lock_type", &lock_type) < 0) {
            return -1;
        }
    }

    return 0;
}

static int __deconstrcut(Producer *producer)
{
    dbg_str(CONCURRENT_DETAIL, "producer deconstruct, producer addr:%p", producer);
    object_destroy(producer->workers);

    return 0;
}

/*
 * 等待 event 线程进入 RUNNING 状态。
 * server 启动失败时(比如端口被占用)事件线程不会起来, 这里必须超时返回,
 * 否则会一直死等下去。
 */
static int __wait_producer_ready(Producer *producer)
{
    int i;

    for (i = 0; i < 50; i++) {
        if (producer->parent.flags >= EVTHREAD_STATE_RUNNING) {
            return 0;
        }
        dbg_str(DBG_VIP, "default_producer not ready, waiting...");
        usleep(100);
    }

    dbg_str(EV_WARN, "default_producer not ready, timeout");
    return -1;
}

static int __add_worker(Producer *producer, void *worker)
{
    Worker *w            = (Worker *)worker;
    Event_Thread *thread = &producer->parent;
    List *workers_list   = producer->workers;

    if (__wait_producer_ready(producer) < 0) {
        return -1;
    }

    dbg_str(CONCURRENT_VIP, "producer %p add worker, worker:%p, fd:%d",
            producer, worker, w->event.ev_fd);

    w->producer = producer;
    thread->add_event(thread, (void *)&w->event);
    workers_list->add(workers_list, worker);

    return 0;
}

static int __del_worker(Producer *producer, void *worker)
{
    Worker *w            = (Worker *)worker;
    Event_Thread *thread = &producer->parent;
    List *workers_list   = producer->workers;

    if (__wait_producer_ready(producer) < 0) {
        /*
         * 事件线程没起来, 不能动事件列表;
         * 但 worker 列表一定要摘干净, 否则 worker 被释放后链表里还留着野指针,
         * 后面遍历这个链表时会崩。
         */
        workers_list->remove_element(workers_list, worker);
        return -1;
    }

    dbg_str(CONCURRENT_DETAIL, "producer %p del worker, worker:%p, fd:%d",
            producer, worker, w->event.ev_fd);

    w->producer = producer;
    thread->del_event(thread, (void *)&w->event);
    workers_list->remove_element(workers_list, worker);
}

static int __train_worker(Producer *producer, void *worker)
{
    Worker *w            = (Worker *)worker;
    Event_Thread *thread = &producer->parent;
    List *workers_list   = producer->workers;

    while (producer->parent.flags < EVTHREAD_STATE_RUNNING){
        dbg_str(DBG_VIP, "default_producer not ready, waiting...");
        usleep(100);
    }

    dbg_str(CONCURRENT_DETAIL, "producer %p train worker, worker:%p, fd:%d",
            producer, worker, w->event.ev_fd);

    thread->update_event(thread, (void *)&w->event);

    return 0;
}

static int __add_dispatcher(Producer *producer, void *worker)
{
}

static int __del_dispatcher(Producer *producer, void *worker)
{
}

static int __close(Producer *producer)
{
    Event_Thread *thread = &producer->parent;

    thread->stop(thread);

    return 0;
}

static class_info_entry_t producer_class_info[] = {
    Init_Obj___Entry(0 , Event_Thread, parent),
    Init_Nfunc_Entry(1 , Producer, construct, __construct),
    Init_Nfunc_Entry(2 , Producer, deconstruct, __deconstrcut),
    Init_Vfunc_Entry(3 , Producer, add_worker, __add_worker),
    Init_Vfunc_Entry(4 , Producer, del_worker, __del_worker),
    Init_Vfunc_Entry(5 , Producer, train_worker, __train_worker),
    Init_Vfunc_Entry(6 , Producer, add_dispatcher, __add_dispatcher),
    Init_Vfunc_Entry(7 , Producer, del_dispatcher, __del_dispatcher),
    Init_Vfunc_Entry(8 , Producer, start, NULL),
    Init_Vfunc_Entry(9 , Producer, close, __close),
    Init_End___Entry(10, Producer),
};
REGISTER_CLASS(Producer, producer_class_info);

Producer *producer_get_default_instance()
{
    return global_default_producer;
}

int producer_init_default_instance()
{
    Producer *producer;
    allocator_t *allocator = allocator_get_default_instance();

    dbg_str(DBG_VIP, "producer_init_default_instance");
    producer = OBJECT_NEW(allocator, Producer, NULL);
    global_default_producer = producer;

    producer->start(producer);

    return 0;
}

int producer_destroy_default_instance()
{
    Producer *producer = producer_get_default_instance();

    while (producer->parent.flags < EVTHREAD_STATE_RUNNING){
        dbg_str(DBG_VIP, "default_producer not ready, waiting...");
        usleep(100);
    }
    producer->close(producer);
    while (producer->parent.flags != EVTHREAD_STATE_DESTROYED) {
        dbg_str(DBG_VIP, "waiting producer to stop ...");
        usleep(100);
    } 

    object_destroy(producer);
    dbg_str(DBG_VIP, "producer destroyed default instance.");

    return 0;
}

/**
 * @file SSH_Server.c
 * @Synopsis  
 * @author alan lin
 * @version 
 * @date 2019-06-19
 */

#include <libobject/net/ssh/Server.h>

static int __construct(SSH_Server *server, char *init_str)
{
    return 0;
}

static int __deconstruct(SSH_Server *server)
{
    return 0;
}

DEFINE_CLASS(
    EXTENDS(SSH_Server, Obj),
    Class_NFunc_Entry(construct, __construct),
    Class_NFunc_Entry(deconstruct, __deconstruct)
);


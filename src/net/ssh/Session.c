/**
 * @file SSH_Session.c
 * @Synopsis  
 * @author alan lin
 * @version 
 * @date 2019-06-19
 */

#include <libobject/net/ssh/Session.h>

static int __construct(SSH_Session *session, char *init_str)
{
    return 0;
}

static int __deconstruct(SSH_Session *session)
{
    return 0;
}

DEFINE_CLASS(
    EXTENDS(SSH_Session, Obj),
    Class_NFunc_Entry(construct, __construct),
    Class_NFunc_Entry(deconstruct, __deconstruct)
);


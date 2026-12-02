/**
 * @file Module.c
 * @Synopsis  
 * @author alan lin
 * @version 
 * @date 2019-06-19
 */

#include "Module.h"

static int __construct(Module *module, char *init_str)
{
    return 0;
}

static int __deconstruct(Module *module)
{
    return 0;
}

DEFINE_CLASS(
    EXTENDS(Module, Obj),
    Class_NFunc_Entry(construct, __construct),
    Class_NFunc_Entry(deconstruct, __deconstruct)
);
/**
 * @file Command.c
 * @Synopsis  
 * @author alan lin
 * @version 
 * @date 2019-05-19
 */
#include <libobject/argument/Application.h>
#include "Module_Command.h"

static int __run_command(Module_Command *command)
{
    int argc, i;
    char **argv;
    Command *c = (Command *)command;

    dbg_str(DBG_VIP, "module command");

    argc = c->argc;
    argv = c->argv;

    for (i = 0; i < argc; i++) {
        dbg_str(DBG_VIP, "argv[%d]: %s", i, argv[i]);
    }

    dbg_str(DBG_VIP, "module command end");

    return 1;
}
static int __construct(Module_Command *command, char *init_str)
{
    command->set(command, "/Command/name", "module");

    return 0;
}

static int __deconstruct(Module_Command *command)
{
    return 0;
}

DEFINE_COMMAND(
    EXTENDS(Module_Command, Command),
    Class_NFunc_Entry(construct, __construct),
    Class_NFunc_Entry(deconstruct, __deconstruct),
    Class_VFunc_Entry(set, NULL),
    Class_VFunc_Entry(get, NULL),
    Class_VFunc_Entry(run_command, __run_command)
);

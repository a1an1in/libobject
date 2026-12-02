#ifndef __SSH_COMMAND_H__
#define __SSH_COMMAND_H__

#include <libobject/argument/Command.h>

/*
 * 命令行：xtools ssh -H host [-p port] -u user -P password -c "command"
 * 认证与执行成功后，stdout/stderr 直接输出到终端。
 */
typedef struct SSH_Command_s SSH_Command;

struct SSH_Command_s {
    Command parent;

    int (*construct)(SSH_Command *command, char *init_str);
    int (*deconstruct)(SSH_Command *command);
    int (*set)(SSH_Command *command, char *attrib, void *value);
    void *(*get)(SSH_Command *obj, char *attrib);
    char *(*to_json)(SSH_Command *obj);

    /* virtual methods reimplement */
    int (*run_command)(SSH_Command *command);

    /* attribs */
    char *host;
    char *port;
    char *user;
    char *password;
    char *key;
    char *command;
};

#endif

#ifndef __SSH_COMMAND_H__
#define __SSH_COMMAND_H__

#include <libobject/argument/Command.h>

/*
 * 命令行（OpenSSH 风格）：
 *   xtools ssh [-p port] [-k identity] [-P password] [user@]host [command...]
 * 密码 -P 是扩展选项；用户/命令均使用位置参数。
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
    char *port;
    char *password;
    char *key;
};

#endif

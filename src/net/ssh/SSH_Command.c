/**
 * @file SSH_Command.c
 * @Synopsis  xtools ssh：连接、密码认证、执行命令
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/argument/Command.h>
#include <libobject/argument/Application.h>
#include <libobject/net/ssh/Client.h>
#include <libobject/net/ssh/SSH_Command.h>

static int ssh_command_option_str_callback(Option *option, void *opaque)
{
    char **slot = (char **)opaque;

    if (slot == NULL || option == NULL || option->value == NULL) {
        return 0;
    }
    *slot = STR2A(option->value);

    return 1;
}

static int ssh_command_on_stdout(void *ctx, const uint8_t *data, int len)
{
    (void)ctx;
    fwrite(data, 1, (size_t)len, stdout);
    fflush(stdout);

    return 1;
}

static int ssh_command_on_stderr(void *ctx, const uint8_t *data, int len)
{
    (void)ctx;
    fwrite(data, 1, (size_t)len, stderr);
    fflush(stderr);

    return 1;
}

static int ssh_command_copy_str(char *dst, int cap, const char *src)
{
    int n;

    if (dst == NULL || src == NULL || cap <= 0) {
        return -1;
    }
    n = snprintf(dst, (size_t)cap, "%s", src);

    return (n < 0 || n >= cap) ? -1 : 1;
}

/* 把位置参数拼成远程命令（空格分隔） */
static int ssh_command_append_token(char *dst, int cap, int *len, const char *token)
{
    int n = (int)strlen(token);

    if (*len + n + (*len > 0 ? 1 : 0) + 1 > cap) {
        return -1;
    }
    if (*len > 0) {
        dst[(*len)++] = ' ';
    }
    memcpy(dst + *len, token, (size_t)n);
    *len += n;
    dst[*len] = '\0';

    return 1;
}

static int __construct(SSH_Command *command, char *init_str)
{
    Command *c = (Command *)command;
    int one = 1;

    c->set(c, "/Command/name", "ssh");
    c->set(c, "/Command/description",
           "SSH client: [user@]host [command...]");
    /* 选项只能放在 host 之前；host 之后的 token 都属于远程命令 */
    c->set(c, "/Command/options_only_before_first_arg", &one);

    c->add_argument(c, "", "[user@]host [command...]", NULL, NULL);

    c->add_option(c, "--port", "-p", "22",
                  "target port (default 22)", ssh_command_option_str_callback,
                  &command->port);
    c->add_option(c, "--key", "-k", "",
                  "unencrypted OpenSSH Ed25519 private key (publickey auth)",
                  ssh_command_option_str_callback, &command->key);
    c->add_option(c, "--password", "-P", "",
                  "login password (password auth)", ssh_command_option_str_callback,
                  &command->password);

    return 0;
}

static int __deconstruct(SSH_Command *command)
{
    return 0;
}

static int __run_command(SSH_Command *command)
{
    allocator_t *allocator = allocator_get_default_instance();
    SSH_Client *client = NULL;
    char host[256] = {0}, user[128] = {0}, cmd[2048] = {0};
    int cmd_len = 0, exit_status = -1;
    int i, ret = 0;
    const char *pos_host = NULL;
    Argument *arg = NULL;
    const char *at = NULL;
    const char *u = NULL;
    const char *v = NULL;
    int n = 0;

    TRY {
        /* 位置参数：[user@]host [command...] */
        arg = command->parent.get_argment(&command->parent, 0);
        if (arg != NULL && arg->value != NULL) {
            pos_host = STR2A(arg->value);
        }
        THROW_IF(pos_host == NULL || pos_host[0] == '\0', -1);

        {
            at = strrchr(pos_host, '@');

            if (at != NULL) {
                n = (int)(at - pos_host);

                if (n > 0) {
                    THROW_IF(n >= (int)sizeof(user), -1);
                    memcpy(user, pos_host, (size_t)n);
                    user[n] = '\0';
                }
                pos_host = at + 1;
            }
        }
        EXEC(ssh_command_copy_str(host, sizeof(host), pos_host));
        THROW_IF(host[0] == '\0', -1);

        if (user[0] == '\0') {
            u = getenv("USERNAME");

            if (u == NULL) {
                u = getenv("USER");
            }
            THROW_IF(u == NULL || u[0] == '\0', -1);
            EXEC(ssh_command_copy_str(user, sizeof(user), u));
        }

        for (i = 1; ; i++) {
            arg = command->parent.get_argment(&command->parent, i);
            if (arg == NULL || arg->value == NULL) {
                break;
            }
            v = STR2A(arg->value);
            if (v == NULL || v[0] == '\0') {
                break;          /* 自动补齐的空参数 */
            }
            EXEC(ssh_command_append_token(cmd, sizeof(cmd), &cmd_len, v));
        }
        THROW_IF(cmd[0] == '\0', -1);

        THROW_IF((command->password == NULL || command->password[0] == '\0') &&
                 (command->key == NULL || command->key[0] == '\0'), -1);

        client = object_new(allocator, "SSH_Client", NULL);
        THROW_IF(client == NULL, -1);

        EXEC(client->connect(client, host,
                             (command->port != NULL && command->port[0] != '\0')
                             ? command->port : "22"));

        if (command->key != NULL && command->key[0] != '\0') {
            EXEC(client->auth_publickey(client, user, command->key));
        } else {
            EXEC(client->auth_password(client, user, command->password));
        }

        EXEC(client->exec(client, cmd,
                          ssh_command_on_stdout, ssh_command_on_stderr, NULL, &exit_status));

        if (exit_status != 0) {
            dbg_str(DBG_ERROR, "ssh: remote exit status %d", exit_status);
            THROW(-1);
        }
    } CATCH (ret) {
        dbg_str(DBG_ERROR, "ssh command failed");
    } FINALLY {
        object_destroy(client);
    }

    return ret;
}

static class_info_entry_t ssh_command_class_info[] = {
    Init_Obj___Entry(0, Command, parent),
    Init_Nfunc_Entry(1, SSH_Command, construct, __construct),
    Init_Nfunc_Entry(2, SSH_Command, deconstruct, __deconstruct),
    Init_Vfunc_Entry(3, SSH_Command, run_command, __run_command),
    Init_End___Entry(4, SSH_Command),
};
REGISTER_APP_CMD(SSH_Command, ssh_command_class_info);

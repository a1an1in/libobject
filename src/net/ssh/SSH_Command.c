/**
 * @file SSH_Command.c
 * @Synopsis  xtools ssh：连接、密码认证、执行命令
 */

#include <stdio.h>
#include <string.h>
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/argument/Command.h>
#include <libobject/argument/Application.h>
#include <libobject/net/ssh/Client.h>
#include <libobject/net/ssh/SSH_Command.h>

static int __option_str_callback(Option *option, void *opaque)
{
    char **slot = (char **)opaque;

    if (slot == NULL || option == NULL || option->value == NULL) {
        return 0;
    }
    *slot = STR2A(option->value);

    return 1;
}

static int __on_stdout(void *ctx, const uint8_t *data, int len)
{
    (void)ctx;
    fwrite(data, 1, (size_t)len, stdout);
    fflush(stdout);

    return 1;
}

static int __on_stderr(void *ctx, const uint8_t *data, int len)
{
    (void)ctx;
    fwrite(data, 1, (size_t)len, stderr);
    fflush(stderr);

    return 1;
}

static int __construct(SSH_Command *command, char *init_str)
{
    Command *c = (Command *)command;

    c->set(c, "/Command/name", "ssh");
    c->set(c, "/Command/description",
           "SSH client: connect, password auth, exec a command");

    c->add_option(c, "--host", "-H", "",
                  "target host (required)", __option_str_callback,
                  &command->host);
    c->add_option(c, "--port", "-p", "22",
                  "target port (default 22)", __option_str_callback,
                  &command->port);
    c->add_option(c, "--user", "-u", "",
                  "login user (required)", __option_str_callback,
                  &command->user);
    c->add_option(c, "--password", "-P", "",
                  "login password (password auth)", __option_str_callback,
                  &command->password);
    c->add_option(c, "--key", "-k", "",
                  "unencrypted OpenSSH Ed25519 private key (publickey auth)",
                  __option_str_callback, &command->key);
    c->add_option(c, "--command", "-c", "",
                  "command to execute (required)", __option_str_callback,
                  &command->command);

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
    int exit_status = -1;
    int ret = 0;

    TRY {
        THROW_IF(command->host == NULL || command->host[0] == '\0', -1);
        THROW_IF(command->user == NULL || command->user[0] == '\0', -1);
        THROW_IF((command->password == NULL || command->password[0] == '\0') &&
                 (command->key == NULL || command->key[0] == '\0'), -1);
        THROW_IF(command->command == NULL || command->command[0] == '\0', -1);

        client = object_new(allocator, "SSH_Client", NULL);
        THROW_IF(client == NULL, -1);

        EXEC(client->connect(client, command->host,
                             (command->port != NULL && command->port[0] != '\0')
                             ? command->port : "22"));

        if (command->key != NULL && command->key[0] != '\0') {
            EXEC(client->auth_publickey(client, command->user, command->key));
        } else {
            EXEC(client->auth_password(client, command->user,
                                       command->password));
        }

        EXEC(client->exec(client, command->command,
                          __on_stdout, __on_stderr, NULL, &exit_status));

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

/**
 * @file Command.c
 * @Synopsis  
 * @author alan lin
 * @version 
 * @date 2019-05-19
 */
#include <dlfcn.h>
#include <libobject/core/io/File.h>
#include <libobject/argument/Application.h>
#include <libobject/argument/Argument.h>
#include <libobject/net/http/Client.h>
#include <libobject/net/url/Url.h>
#include <libobject/net/http/Httpd_Command.h>
#include <libobject/scripts/fshell/FShell.h>
#include <libobject/concurrent/event_api.h>


static int __option_version_callback(Option *option, void *opaque)
{
    Http_Server *server = (Http_Server *)opaque;

    dbg_str(DBG_VIP,"option_version_action_callback:%s", "version:0.0.1");
}

static int __option_host_callback(Option *option, void *opaque)
{
    Http_Server *server = (Http_Server *)opaque;

    dbg_str(DBG_VIP,"option_host_action_callback:%s", STR2A(option->value));

    return server->set(server, "/Http_Server/host", STR2A(option->value));
}

static int __option_service_callback(Option *option, void *opaque)
{
    Http_Server *server = (Http_Server *)opaque;

    dbg_str(DBG_VIP,"option_host_action_callback:%s", STR2A(option->value));

    return server->set(server, "/Http_Server/service", STR2A(option->value));
}

static int __option_no_loop_callback(Option *option, void *opaque)
{
    Httpd_Command *c = (Httpd_Command *)opaque;

    c->loop_flag = 0;
    dbg_str(DBG_VIP,"run option_no_loop_callback");

    return 1;
}

static int __construct(Httpd_Command *command, char *init_str)
{
    Http_Server *server;
    Command *c = (Command *)command;
    int value_type = VALUE_TYPE_OBJ_POINTER;
    uint8_t trustee_flag = 1;
    Map *plugins;

    dbg_str(DBG_VIP, "construct httpd");
    server = object_new(c->parent.allocator, "Http_Server", NULL);
    server->set(server, "/Http_Server/root", "./webroot");
    command->server = server;
    command->loop_flag = 1;

    http_server_register_builtin_handlers(command);

    c->add_option(c, "--version", "-v", "false", "display version", __option_version_callback, server);
    c->add_option(c, "--host", "-h", "", "set server ip address", __option_host_callback, server);
    c->add_option(c, "--service", "-s", "", "set server ip port", __option_service_callback, server);
    c->add_option(c, "--no-loop", "", NULL, "don't loop httpd", __option_no_loop_callback, command);
    
    c->set(c, "/Command/name", "httpd");
    c->set(c, "/Command/description", "nginx is mimic nginx and is used in much the same way.");

        /* 2.construct plugins vector */
    plugins = object_new(c->parent.allocator, "RBTree_Map", NULL);
    plugins->set_cmp_func(plugins, string_key_cmp_func);
    plugins->set(plugins, "/Map/value_type", &value_type);
    plugins->set(plugins, "/Map/trustee_flag", &trustee_flag);
    command->plugins = plugins;

    return 0;
}

static int __deconstruct(Httpd_Command *command)
{
    dbg_str(DBG_VIP, "deconstruct httpd");

    http_server_deregister_buitin_handlers(command);

    object_destroy(command->plugins);
    object_destroy(command->server);

    return 0;
}

#define HTTPD_SERVICE_MAX_LEN 32
#define HTTPD_PATH_MAX_LEN    512

static int __httpd_service_name(Http_Server *server, char *buf, int len)
{
    const char *service;
    const char *p;

    if (buf == NULL || len <= 0) {
        return -1;
    }

    if (server == NULL || server->service == NULL) {
        snprintf(buf, len, "8081");
        return 0;
    }

    service = STR2A(server->service);
    if (service == NULL || service[0] == '\0') {
        snprintf(buf, len, "8081");
        return 0;
    }

    for (p = service; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            dbg_str(DBG_ERROR, "invalid httpd service:%s", service);
            return -1;
        }
    }

    snprintf(buf, len, "%s", service);
    return 0;
}

static int __httpd_base_dir(Httpd_Command *command, char *buf, int len)
{
    Application *app = get_global_application();
    char service[HTTPD_SERVICE_MAX_LEN];

    if (app == NULL || command == NULL || command->server == NULL) {
        return -1;
    }

    if (__httpd_service_name(command->server, service, sizeof(service)) < 0) {
        return -1;
    }

    snprintf(buf, len, "%s/httpd/%s", STR2A(app->root), service);
    return 0;
}

static int __run_command(Httpd_Command *command)
{
    struct event_base *event_base;
    Http_Server *server = command->server;
    char base[HTTPD_PATH_MAX_LEN] = {0};
    char webroot[HTTPD_PATH_MAX_LEN] = {0};
    char plugins[HTTPD_PATH_MAX_LEN] = {0};
    char path[HTTPD_PATH_MAX_LEN] = {0};
    Application *app;
    int ret = 0;

    TRY {
        app = get_global_application();

        /* --service 在 run_option_actions 阶段已写入 server->service，
         * 这里必须在拼路径之前补默认值。 */
        if (server->host == NULL) {
            server->set(server, "host", "127.0.0.1");
        }
        if (server->service == NULL) {
            server->set(server, "service", "8081");
        }

        EXEC(__httpd_base_dir(command, base, sizeof(base)));
        snprintf(webroot, sizeof(webroot), "%s/webroot", base);
        snprintf(plugins, sizeof(plugins), "%s/plugins", base);

        server->set(server, "/Http_Server/root", webroot);

        /* 逐层创建，避免 httpd/<port> 父目录不存在导致 webroot/plugins 创建失败 */
        snprintf(path, sizeof(path), "%s/httpd", STR2A(app->root));
        fs_mkdir(path, 0777);
        fs_mkdir(base, 0777);
        fs_mkdir(webroot, 0777);
        fs_mkdir(plugins, 0777);
        dbg_str(DBG_VIP, "httpd root:%s", plugins);

        EXEC(command->load_plugins(command));

        EXEC(server->start(server));

        if (command->loop_flag == 1) {
            event_base = event_base_get_default_instance();
            while (event_base->eb->break_flag == 0) {
                sleep(1);
            }
        }

    } CATCH (ret) {} FINALLY {}

    return ret;
}

static int __load_plugin(Httpd_Command *command, char *name, char *path, char *json, void *opaque)
{
    Map *plugins = command->plugins;
    allocator_t *allocator = command->parent.parent.allocator;
    Application *app;
    FShell *shell;
    Command *c;
    int ret;

    TRY {
        dbg_str(DBG_VIP, "application load plugin, plugin class name:%s, path:%s", name, path);
        dbg_str(DBG_INFO, "application load plugin, json:%s", json);
        app = get_global_application();
        shell = app->fshell;
        EXEC(shell->load(shell, path, RTLD_LOCAL | RTLD_LAZY));
        c = object_new(allocator, name, json);
        /* http plugin 需要http server， 所有通过opaque传入。 */
        c->opaque = opaque;

        plugins->add(plugins, STR2A(c->name), c);
        dbg_str(DBG_VIP, "application run plugin %s.", name);
        EXEC(c->run_command(c));
    } CATCH (ret) {} FINALLY {}

    return ret;
}

static int __load_plugins(Httpd_Command *command)
{
    allocator_t *allocator;
    File *file = NULL;
    char base[HTTPD_PATH_MAX_LEN] = {0};
    char path[HTTPD_PATH_MAX_LEN] = {0};
    char content[4096] = {0};
    char *out;
    cjson_t *root = NULL, *item, *name, *config, *plugin_path;
    int ret, array_size = 0, i;

    TRY {
        EXEC(__httpd_base_dir(command, base, sizeof(base)));
        snprintf(path, sizeof(path), "%s/plugins/http_plugin.json", base);

        if (!fs_is_exist(path)) { return 0; }
        dbg_str(DBG_VIP, "httpd root:%s", path);
        allocator = command->parent.parent.allocator;
        file = object_new(allocator, "File", NULL);
        file->open(file, path, "r+");
        ret = file->read(file, content, sizeof(content));
        memset(content + ret, 0, sizeof(content) - ret);

        root = cjson_parse(content);
        array_size = cjson_get_array_size(root);

        for (i = 0; i < array_size; i++) {
            item = cjson_get_array_item(root, i);
            name = cjson_get_object_item(item, "class_name");
            config = cjson_get_object_item(item, "config");
            plugin_path = cjson_get_object_item(item, "path");

            if (!fs_is_exist(plugin_path->valuestring)) continue;
            out = cjson_print(config);
            EXEC(__load_plugin(command, name->valuestring, plugin_path->valuestring, out, command));
            free(out);
        }
    } CATCH (ret) {} FINALLY {
        if (file != NULL) {
            object_destroy(file);
        }
        if (root != NULL) {
            cjson_delete(root);
        }
    }

    return ret;
}

static class_info_entry_t httpd_command_class_info[] = {
    Init_Obj___Entry(0, Command, parent),
    Init_Nfunc_Entry(1, Httpd_Command, construct, __construct),
    Init_Nfunc_Entry(2, Httpd_Command, deconstruct, __deconstruct),
    Init_Vfunc_Entry(3, Httpd_Command, run_command, __run_command),
    Init_Vfunc_Entry(4, Httpd_Command, load_plugins, __load_plugins),
    Init_End___Entry(5, Httpd_Command),
};
REGISTER_APP_CMD(Httpd_Command, httpd_command_class_info);

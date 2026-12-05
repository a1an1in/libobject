#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#if (!defined(WINDOWS_USER_MODE))
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
#include <libobject/core/utils/dbg/debug.h>
#include <libobject/core/Vector.h>
#include <libobject/core/Struct_Adapter.h>
#include <libobject/argument/Application.h>
#include <libobject/mockery/Mockery_Command.h>
#include <libobject/mockery/mockery.h>

static int mockery_result_struct_custom_to_json(cjson_t *root, void *element)
{
    cjson_t *item = NULL;
    init_func_entry_t *o = (init_func_entry_t *)element;

    item = cjson_create_object();
    cjson_add_string_to_object(item, "func_name", o->func_name);
    cjson_add_string_to_object(item, "file_name", o->file);
    cjson_add_number_to_object(item, "line", o->line);
    if (item != NULL) {
        cjson_add_item_to_array(root, item);
    }

    return 1;
}

static int mockery_result_struct_custom_free(allocator_t *allocator, init_func_entry_t *value)
{
    free(value);

    return 1;
}

/**
 * 这个函数会运行所有的mockery test functions.
 *
 * 返回: 1 = 全部通过; -1 = 有用例失败。
 */
int execute_test_funcs(Mockery_Command *command) 
{
    int i, size = 0, ret;
    init_func_entry_t *element;
    Vector *failed;
    reg_heap_t * reg_heap = get_global_testfunc_reg_heap();

    size = reg_heap_size(reg_heap);
    failed = command->failed_cases;
    for (i = 0; i < size; i++) {
        reg_heap_remove(reg_heap, (void **)&element);

        if (element->type == FUNC_ENTRY_TYPE_CMD) {
            free(element);
            continue;
        }
        if (element->args_count == 1) {
            ret = element->func1((void *)element);
        } else if (element->args_count == 3) {
            ret = element->func3((void *)element, command->argc, command->argv);
        } else {
            free(element);
            continue;
        }

        if (ret <= 0) {
            dbg_str(DBG_ERROR, "test failed, func_name = %s,  file = %s, line = %d",
                    element->func_name, element->file, element->line);
            failed->add(failed, element);
        } else {
            dbg_str(DBG_VIP, "test suc, func_name = %s,  file = %s, line = %d",
                    element->func_name, element->file, element->line);
            free(element);
        }
    }

    reg_heap_destroy(reg_heap);

    if (failed->count(failed) > 0) {
        return -1;
    }

    return 1;
}

/**
 * 这个函数只会运行匹配的mockery test functions.
 *
 * 返回: 1 = 匹配到的用例全部通过; -1 = 有用例失败或没匹配到任何用例。
 */
int execute_designated_func(Mockery_Command *command, char *func_name, int arg1, char **arg2) 
{
    int i, size = 0, ret;
    init_func_entry_t *element;
    Vector *failed;
    reg_heap_t * reg_heap = get_global_testfunc_reg_heap();
    int flag = 0, fail_count = 0;

    size = reg_heap_size(reg_heap);
    failed = command->failed_cases;
    for (i = 0; i < size; i++) {
        reg_heap_remove(reg_heap, (void **)&element);

        if ((element->type == FUNC_ENTRY_TYPE_CMD) || 
            (strncmp(element->func_name, func_name, strlen(func_name)) != 0)) {
            free(element);
            continue;
        }

        if (element->args_count == 1) {
            ret = element->func1((void *)element);
            flag = 1;
        } else if (element->args_count == 3) {
            ret = element->func3((void *)element, arg1, arg2);
            flag = 1;
        } else {
            free(element);
            continue;
        }

        if (ret <= 0) {
            dbg_str(DBG_ERROR, "command failed, func_name = %s,  file = %s, line = %d", 
                    element->func_name, element->file, element->line);
            failed->add(failed, element);
            fail_count++;
        } else {
            dbg_str(DBG_WIP, "command suc, func_name = %s,  file = %s, line = %d", 
                    element->func_name, element->file, element->line);
            free(element);
        }
    }

    if (flag == 0) {
        dbg_str(DBG_ERROR, "not found func_name = %s register map", func_name);
    }

    reg_heap_destroy(reg_heap);

    if (flag == 0 || fail_count > 0) {
        dbg_str(DBG_ERROR, "test failed, failed cases: %s", failed->to_json(failed));
        return -1;
    }

    return 1;
}

/**
 * 这个函数只会运行匹配的mockery test command.
 *
 * 返回: 1 = 匹配到的命令全部执行成功; -1 = 有失败或没匹配到任何命令。
 */
int execute_designated_cmd(Mockery_Command *command, char *func_name, int arg1, char **arg2) 
{
    int i, size = 0, ret;
    init_func_entry_t *element;
    Vector *failed;
    reg_heap_t * reg_heap = get_global_testfunc_reg_heap();
    int flag = 0, fail_count = 0;

    size = reg_heap_size(reg_heap);
    failed = command->failed_cases;
    for (i = 0; i < size; i++) {
        reg_heap_remove(reg_heap, (void **)&element);

        if ((element->type != FUNC_ENTRY_TYPE_CMD) || 
            (strncmp(element->func_name, func_name, strlen(func_name)) != 0)) {
            free(element);
            continue;
        }

        if (element->args_count == 1) {
            ret = element->func1((void *)element);
            flag = 1;
        } else if (element->args_count == 3) {
            ret = element->func3((void *)element, arg1, arg2);
            flag = 1;
        } else {
            free(element);
            continue;
        }

        if (ret <= 0) {
            dbg_str(DBG_ERROR, "command failed, func_name = %s,  file = %s, line = %d", 
                    element->func_name, element->file, element->line);
            failed->add(failed, element);
            fail_count++;
        } else {
            dbg_str(DBG_VIP, "command suc, func_name = %s,  file = %s, line = %d", 
                    element->func_name, element->file, element->line);
            free(element);
        }
    }

    if (flag == 0) {
        dbg_str(DBG_ERROR, "not found func_name = %s register map", func_name);
    }

    reg_heap_destroy(reg_heap);

    if (flag == 0 || fail_count > 0) {
        dbg_str(DBG_ERROR, "test failed, failed cases: %s", failed->to_json(failed));
        return -1;
    }

    return 1;
}

static int __option_load_callback(Option *option, void *opaque)
{
    Mockery_Command *c = (Mockery_Command *)opaque;
    c->load_lib_path = STR2A(option->value);
    return 1;
}

static int __run_command(Mockery_Command *command)
{
    Vector *failed = command->failed_cases;
    void *lib_handle = NULL;
    int ret = 1;
#if (!defined(WINDOWS_USER_MODE))
    int lock_fd = -1;
#endif

    dbg_str(DBG_VIP, "mockery %s start", command->func_name);

    /* 如果指定了 --load，先 dlopen 加载测试库，触发 constructor 注册测试函数 */
    if (command->load_lib_path != NULL) {
        dbg_str(DBG_VIP, "mockery loading test lib: %s", command->load_lib_path);
        lib_handle = dlopen(command->load_lib_path, RTLD_NOW | RTLD_GLOBAL);
        if (lib_handle == NULL) {
            dbg_str(DBG_ERROR, "mockery failed to load test lib: %s, dlerror: %s",
                    command->load_lib_path, dlerror());
            return -1;
        }
        dbg_str(DBG_VIP, "mockery loaded test lib: %s", command->load_lib_path);
    }

#if (!defined(WINDOWS_USER_MODE))
    /* 同一台机器上串行化 mockery，避免固定端口和共享输出目录冲突 */
    lock_fd = open("/tmp/libobject_mockery_test.lock", O_CREAT | O_RDWR, 0666);
    if (lock_fd >= 0) {
        while (flock(lock_fd, LOCK_EX) != 0 && errno == EINTR) {
        }
    }
#endif

    /* -f和arg为all， 则运行所有test */
    if (command->func_name != NULL && strcmp(command->func_name, "all") == 0 && command->function_flag == 1) {
        ret = execute_test_funcs(command);
        dbg_str(DBG_VIP, "mockery test failed results:%s", failed->to_json(failed));
    /* -f和arg为test函数名， 则运行匹配的mockery test */
    } else if (command->argument_flag == 1 && command->function_flag == 1) {
        ret = execute_designated_func(command, command->func_name, command->argc, command->argv);
    /* 只指定arg， 则运行匹配的mockery cmd */
    } else if (command->argument_flag == 1 && command->function_flag != 1) {
        ret = execute_designated_cmd(command, command->func_name, command->argc, command->argv);
    }

#if (!defined(WINDOWS_USER_MODE))
    if (lock_fd >= 0) {
        flock(lock_fd, LOCK_UN);
        close(lock_fd);
    }
#endif

    if (lib_handle != NULL) {
        dlclose(lib_handle);
    }

    dbg_str(DBG_WIP, "mockery %s end", command->func_name);
    debugger_set_all_businesses_level(debugger_gp, 1, 4);

    /* 把用例成败带回上层(Application 的 EXEC 只在 <0 时抛异常),
     * 这样 main 的退出码才能如实反映测试结果 */
    return ret;
}

static int __option_mockery_function_callback(Option *option, void *opaque)
{
    Mockery_Command *c = (Mockery_Command *)opaque;
    c->function_flag = 1;

    return 1;
}

static int __argument_action_callback(Argument *argu, void *opaque)
{
    Mockery_Command *command = (Mockery_Command *)opaque;
    String *str;
    Argument *a;
    char *arg, **argv = command->argv;
    int cnt, i, ret;

    TRY {
        command->argument_flag = 1;
        command->func_name = STR2A(argu->value);
        cnt = command->parent.args->count(command->parent.args);
        // dbg_str(DBG_VIP,"argument_action_callback:%s, args count:%d", STR2A(argu->value), cnt);

        for (i = 0; i < cnt; i++) {
            a = command->parent.get_argment(&command->parent, i);
            THROW_IF(a == NULL, -1);

            // arg = str_trim(STR2A(a->value));
            arg = STR2A(a->value);
            THROW_IF(arg == NULL, -1);
            argv[i] = arg;
            // dbg_str(DBG_VIP,"arg :%s", arg);  
        }
        command->argc = cnt;
    } CATCH (ret) {}

    return ret;
}

static int __construct(Mockery_Command *mockery, char *init_str)
{
    Command *command = (Command *)mockery;
    allocator_t *allocator = command->parent.allocator;
    Vector *failed;
    uint8_t trustee_flag = 1;
    uint8_t value_type = VALUE_TYPE_STRUCT_POINTER;

    command->add_option(command, "--load", "-l", "", "dlopen test lib before running tests", __option_load_callback, command);
    command->add_option(command, "--function", "-f", NULL, "run mockery test function", __option_mockery_function_callback, command);
    command->add_argument(command, "", "function name to exec, which can be test func or command name", __argument_action_callback, command);
    command->set(command, "/Command/name", "mockery");
    command->set(command, "/Command/description", "mockery is used to do functional interface unit testing \n"
                 "                                and system testing. it can also run command like funtion.");

    failed  = object_new(allocator, "Vector", NULL);
    failed->set(failed, "/Vector/trustee_flag", &trustee_flag);
    failed->set(failed, "/Vector/value_type", &value_type);
    failed->set(failed, "/Vector/class_name", "Mockery_Result_Struct_Adapter");

    mockery->failed_cases = failed;

    return 0;
}

static int __deconstruct(Mockery_Command *mockery)
{
    object_destroy(mockery->failed_cases);

    return 0;
}

static class_info_entry_t test_command_class_info[] = {
    Init_Obj___Entry(0, Command, parent),
    Init_Nfunc_Entry(1, Mockery_Command, construct, __construct),
    Init_Nfunc_Entry(2, Mockery_Command, deconstruct, __deconstruct),
    Init_Vfunc_Entry(3, Mockery_Command, run_command, __run_command),
    Init_End___Entry(4, Mockery_Command),
};
REGISTER_APP_CMD(Mockery_Command, test_command_class_info);

int test_mockery_command(TEST_ENTRY *entry, int argc, char **argv)
{
    int len, i;

    dbg_str(DBG_VIP, "test_mockery_command");
    for (i = 0; i < argc; i++) {
        dbg_str(DBG_VIP, "argc:%d, par i:%d value:%s", argc, i, argv[i]);
    }

    return 1;
}
REGISTER_TEST_CMD(test_mockery_command);

typedef Struct_Adapter Mockery_Result_Struct_Adapter;
static class_info_entry_t mockery_result_stuct_adapter[] = {
    Init_Obj___Entry(0, Obj, parent),
    Init_Point_Entry(1, Mockery_Result_Struct_Adapter, free, mockery_result_struct_custom_free),
    Init_Point_Entry(2, Mockery_Result_Struct_Adapter, to_json, mockery_result_struct_custom_to_json),
    Init_End___Entry(3, Mockery_Result_Struct_Adapter),
};
REGISTER_CLASS(Mockery_Result_Struct_Adapter, mockery_result_stuct_adapter);
/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_console.h"
#include "ksh_storage.h"
#include "trlinux.h"

static int emit(long fd, const char *text)
{
    long n = tr_strlen(text);
    return tr_write_all(&shell_platform.io, fd, text, n) == n ? 0 : -1;
}

static int assign(const char *pair)
{
    char key[KSH_KEY];
    int n = 0;
    while (pair[n] && pair[n] != '=') {
        if (n == KSH_KEY - 1) return -1;
        key[n] = pair[n];
        n++;
    }
    if (!pair[n] || tr_strlen(pair) >= KU_APP_TEXT) return -1;
    key[n] = 0;
    return ksh_env_set(&shell_env, key, pair + n + 1);
}

int ksh_console_init(const struct tr_runtime *runtime)
{
    int i;
    if (tr_native_io(&shell_platform.io) || ksh_env_init(&shell_env)) return -1;
    shell_platform.open_input = tr_open_input;
    shell_platform.close_input = tr_close_input;
    shell_platform.file_context = 0;
    if (assign("PATH=/sbin:/bin") || assign("HOME=/") || assign("TERM=linux")) return -1;
    for (i = 0; i < runtime->environment_count; i++)
        if (assign(runtime->startup.envp[i])) return -1;
    return 0;
}

int ksh_console_open(void)
{
    char pid[27];
    if (tr_format_long(tr_getpid(), pid, 27) < 0 ||
        emit(1, "Trinitas kinit (PID ") || emit(1, pid) ||
        emit(1, ")\n") || emit(2, "ksh$ ")) return -1;
    return 0;
}

static int applet(struct ksh_command *cmd)
{
    char *argv[KSH_ARGS + 1];
    char *envp[KSH_ENV + 1];
    int i;
    for (i = 0; i < cmd->argc; i++) argv[i] = cmd->args[i];
    argv[i] = 0;
    for (i = 0; i < shell_env.count; i++) {
        struct ksh_variable *v = &shell_env.variables[i];
        long n = tr_strlen(v->key);
        if (n + 1 + tr_strlen(v->value) >= KU_APP_TEXT) return 2;
        envp[i] = shell_values[i];
        tr_memcpy(envp[i], v->key, n);
        envp[i][n] = '=';
        tr_strcpy_checked(envp[i] + n + 1, KU_APP_TEXT - n - 1, v->value);
    }
    envp[i] = 0;
    return ku_app(cmd->argc, argv, envp, &shell_platform, &shell_workspace);
}

static int run_command(struct ksh_command *cmd)
{
    char *name = cmd->args[0];
    int i;
    if (!tr_strcmp(name, "help"))
        return emit(1, "ksh: help pid export unset NAME=value\n"
                       "kutils: echo env clear true false cat head tail grep wc\n") != 0;
    if (!tr_strcmp(name, "pid") || !tr_strcmp(name, "getpid")) {
        char pid[27];
        if (cmd->argc != 1) return 2;
        if (tr_format_long(tr_getpid(), pid, 27) < 0) return 1;
        return emit(1, pid) || emit(1, "\n");
    }
    if (!tr_strcmp(name, "exit")) {
        emit(2, "ksh: cannot exit the PID 1 console\n");
        return 1;
    }
    if (!tr_strcmp(name, "unset")) {
        for (i = 1; i < cmd->argc; i++)
            if (ksh_env_unset(&shell_env, cmd->args[i])) return 2;
        return 0;
    }
    if (!tr_strcmp(name, "export")) {
        for (i = 1; i < cmd->argc; i++) {
            if (assign(cmd->args[i])) {
                emit(2, "ksh: expected NAME=value within environment limits\n");
                return 2;
            }
        }
        return cmd->argc > 1 ? 0 : 2;
    }
    if (cmd->argc == 1) {
        for (i = 0; name[i]; i++)
            if (name[i] == '=') return assign(name) ? 2 : 0;
    }
    return applet(cmd);
}

static void execute(int length)
{
    struct ksh_error error;
    int i;
    if (ksh_parse(shell_line, length, &shell_env, &shell_plan, &error)) {
        emit(2, "ksh: ");
        emit(2, error.message);
        emit(2, "\n");
        shell_env.status = 2;
        return;
    }
    for (i = 0; i < shell_plan.count; i++) {
        struct ksh_command *cmd = &shell_plan.commands[i];
        if (cmd->pipe_next || cmd->input[0] || cmd->output[0] || cmd->error[0]) {
            emit(2, "ksh: pipes and redirection unavailable in the PID 1 console\n");
            shell_env.status = 2;
            return;
        }
    }
    for (i = 0; i < shell_plan.count; i++)
        shell_env.status = run_command(&shell_plan.commands[i]);
}

int ksh_console_run(void)
{
    int n = 0, overflow = 0, after_cr = 0;
    for (;;) {
        char c;
        if (tr_read(&shell_platform.io, 0, &c, 1) != 1) return 1;
        if (after_cr && c == '\n') { after_cr = 0; continue; }
        after_cr = c == '\r';
        if (c == '\n' || c == '\r' || c == 3 || c == 4) {
            if (emit(1, "\n")) return 1;
            if (c == 3 || c == 4) shell_env.status = 130;
            else if (overflow) {
                emit(2, "ksh: input capacity exceeded\n");
                shell_env.status = 2;
            } else if (n) execute(n);
            n = 0;
            overflow = 0;
            if (emit(2, "ksh$ ")) return 1;
        } else if (c == 8 || c == 127) {
            if (n && !overflow) {
                n--;
                if (emit(1, "\b \b")) return 1;
            }
        } else if ((c >= ' ' || c == '\t') && !overflow) {
            if (n == KSH_CONSOLE_INPUT) overflow = 1;
            else {
                shell_line[n++] = c;
                if (tr_write_all(&shell_platform.io, 1, &c, 1) != 1) return 1;
            }
        }
    }
}

/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_console.h"
#include "ksh_storage.h"
#include "trlinux.h"
#include "kfetch.h"
#include "ku_system.h"

static int emit(long fd, const char *text)
{
    long n = tr_strlen(text);
    return tr_write_all(&terminal.raw, fd, text, n) == n ? 0 : -1;
}

/* Keep CRLF state across the boundary between the prompt and an applet.
 * File data must never pass through terminal character conversion. */
static long read_key(char *c)
{
    for (;;) {
        long n = tr_read(&terminal.raw, 0, c, 1);
        if (n != 1) return n;
        if (terminal.after_cr && *c == '\n') {
            terminal.after_cr = 0;
            continue;
        }
        terminal.after_cr = *c == '\r';
        if (terminal.after_cr) *c = '\n';
        return 1;
    }
}

static long applet_read(void *context, long fd, char *buf, long count)
{
    (void)context;
    long n;
    if (terminal.interrupted) return -1;
    if (fd || !count) return tr_read(&terminal.raw, fd, buf, count);
    n = read_key(buf);
    if (n != 1) return n;
    if (*buf == 4) return 0;
    if (*buf == 3) {
        terminal.interrupted = 1;
        emit(2, "^C\n");
        return -1;
    }
    return 1;
}

static long applet_write(void *context, long fd, const char *buf, long count)
{
    (void)context;
    if (terminal.interrupted) return -1;
    return tr_write(&terminal.raw, fd, buf, count);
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
    if (tr_native_io(&terminal.raw) || ksh_env_init(&shell_env)) return -1;
    shell_platform.io.context = 0;
    shell_platform.io.read = applet_read;
    shell_platform.io.write = applet_write;
    shell_platform.open_input = tr_open_input;
    shell_platform.close_input = tr_close_input;
    shell_platform.file_context = 0;
    if (assign("PATH=/sbin:/bin") || assign("HOME=/") || assign("TERM=linux")) return -1;
    for (i = 0; i < runtime->environment_count; i++)
        if (assign(runtime->startup.envp[i])) return -1;
    if (ksh_refresh_pwd()) emit(2, "ksh: cannot initialize PWD\n");
    return 0;
}

int ksh_console_open(void)
{
    char pid[27];
    if (tr_format_long(tr_getpid(), pid, 27) < 0 ||
#ifdef K3_SERVICES
        emit(1, "Trinitas ksh (PID ") || emit(1, pid) ||
#else
        emit(1, "Trinitas kinit (PID ") || emit(1, pid) ||
#endif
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
    if (!tr_strcmp(argv[0], "uname")) return ku_uname(&terminal.raw, cmd->argc, argv);
    if (!tr_strcmp(argv[0], "uptime")) return ku_uptime(&terminal.raw, cmd->argc, argv);
    if (!tr_strcmp(argv[0], "free")) return ku_free(&terminal.raw, cmd->argc, argv);
    if (!tr_strcmp(argv[0], "kfetch")) {
        const char *term = ksh_env_get(&shell_env, "TERM");
        const char *no_color = ksh_env_get(&shell_env, "NO_COLOR");
        int plain = (term && !tr_strcmp(term, "dumb")) || (no_color && *no_color);
        return kfetch_run(&terminal.raw, cmd->argc, argv, term, plain);
    }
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
    terminal.interrupted = 0;
    int status = ku_app(cmd->argc, argv, envp, &shell_platform, &shell_workspace);
    return terminal.interrupted ? 130 : status;
}

static int run_command(struct ksh_command *cmd)
{
    char *name = cmd->args[0];
    int i;
    if (!tr_strcmp(name, "help"))
        return emit(1, "ksh: help pid cd pwd ls kfetch export unset NAME=value\n"
                       "files: mkdir touch rm cp mv\n"
                       "kutils: echo env clear true false cat head tail grep wc uname uptime free\n") != 0;
    if (!tr_strcmp(name, "cd")) return ksh_cd(cmd);
    if (!tr_strcmp(name, "pwd")) return ksh_pwd(cmd);
    if (!tr_strcmp(name, "ls")) return ksh_ls(cmd);
    if (!tr_strcmp(name, "mkdir") || !tr_strcmp(name, "touch") ||
        !tr_strcmp(name, "rm") || !tr_strcmp(name, "cp") || !tr_strcmp(name, "mv"))
        return ksh_files(cmd);
    if (!tr_strcmp(name, "pid") || !tr_strcmp(name, "getpid")) {
        char pid[27];
        if (cmd->argc != 1) return 2;
        if (tr_format_long(tr_getpid(), pid, 27) < 0) return 1;
        return emit(1, pid) || emit(1, "\n");
    }
    if (!tr_strcmp(name, "exit")) {
#ifdef K3_SERVICES
        if (cmd->argc != 1) return 2;
        tr_syscall(__NR_exit, 0, 0, 0);
#else
        emit(2, "ksh: cannot exit the PID 1 console\n");
#endif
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
    for (i = 0; i < shell_plan.count; i++) {
        shell_env.status = run_command(&shell_plan.commands[i]);
        if (shell_env.status == 130) break;
    }
}

int ksh_console_run(void)
{
    int n = 0, overflow = 0;
#ifdef K3_SERVICES
    char keys[81];
    int at = 0, used = 0;
#endif
    for (;;) {
        char c;
#ifdef K3_SERVICES
        /* The delegated Linux UART returns at most one submitted line.
         * Never read ahead across a handoff to an applet or child job. */
        if (at == used) {
            used = tr_read(&terminal.raw, 0, keys, sizeof(keys));
            if (used <= 0) return 1;
            at = 0;
        }
        c = keys[at++];
        if (terminal.after_cr && c == '\n') {
            terminal.after_cr = 0;
            continue;
        }
        terminal.after_cr = c == '\r';
        if (terminal.after_cr) c = '\n';
#else
        if (read_key(&c) != 1) return 1;
#endif
        if (c == '\n' || c == 3 || c == 4) {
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
#ifdef K3_SERVICES
                int first = n;
                shell_line[n++] = c;
                while (at < used && n < KSH_CONSOLE_INPUT &&
                       ((keys[at] >= ' ' && keys[at] != 127) || keys[at] == '\t'))
                    shell_line[n++] = keys[at++];
                if (tr_write_all(&terminal.raw, 1, shell_line + first, n - first) != n - first)
                    return 1;
#else
                shell_line[n++] = c;
                if (tr_write_all(&terminal.raw, 1, &c, 1) != 1) return 1;
#endif
            }
        }
    }
}

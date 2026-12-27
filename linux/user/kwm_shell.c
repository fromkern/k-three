/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

static void newline(struct terminal_window *term)
{
    term->row = (term->row + 1) % LINES;
    term->column = 0;
    term->lines[term->row][0] = 0;
}

void kwm_print(struct terminal_window *term, const char *s)
{
    while (*s) {
        int c = *s++;
        if (c == '\n') {
            newline(term);
        } else if (c != '\r') {
            if (term->column == COLS)
                newline(term);
            term->lines[term->row][term->column++] = c >= 32 && c <= 126 ? c : '?';
            term->lines[term->row][term->column] = 0;
        }
    }
}

static void child(char **args, char **envp, int *pipe)
{
    tr_close_input(0, pipe[0]);
    tr_close_input(0, desk.fd);
    if (tr_syscall(__NR_dup3, pipe[1], 1, 0) == 1 &&
        tr_syscall(__NR_dup3, pipe[1], 2, 0) == 2) {
        tr_close_input(0, pipe[1]);
        /* Event input belongs to the compositor. A new, writerless pipe
         * supplies EOF to commands that would otherwise consume keys. */
        if (!tr_syscall(__NR_pipe, (long)pipe, 0, 0)) {
            tr_close_input(0, pipe[1]);
            if (!tr_syscall(__NR_dup3, pipe[0], 0, 0)) {
                tr_close_input(0, pipe[0]);
                tr_syscall(__NR_execve, (long)"/bin/kbox", (long)args, (long)envp);
            }
        }
    }
    tr_syscall(__NR_exit, 126, 0, 0);
    __builtin_trap();
}

static void external(struct terminal_window *term, char **args, char **envp)
{
    int pipe[2], status = 0;
    long pid, ret;
    char buffer[82];
    if (tr_syscall(__NR_pipe, (long)pipe, 0, 0)) {
        kwm_print(term, "pipe failed\n");
        return;
    }
    pid = tr_syscall(__NR_fork, 0, 0, 0);
    if (!pid)
        child(args, envp, pipe);
    tr_close_input(0, pipe[1]);
    if (pid < 0) {
        tr_close_input(0, pipe[0]);
        kwm_print(term, "fork failed\n");
        return;
    }
    for (;;) {
        ret = tr_syscall(__NR_read, pipe[0], (long)buffer, 81);
        if (ret == -4)
            continue;
        if (ret <= 0)
            break;
        buffer[ret] = 0;
        kwm_print(term, buffer);
    }
    if (ret < 0)
        kwm_print(term, "pipe read failed\n");
    tr_close_input(0, pipe[0]);
    do {
        ret = tr_syscall(__NR_waitpid, pid, (long)&status, 0);
    } while (ret == -4);
    if (term->column)
        newline(term);
    if (ret != pid)
        kwm_print(term, "wait failed\n");
    else if (status) {
        char number[27];
        tr_format_long(status % 128 ? status % 128 : status / 256, number, sizeof(number));
        kwm_print(term, status % 128 ? "signal " : "exit ");
        kwm_print(term, number);
        newline(term);
    }
}

/* The two consoles keep independent paths and scrollback. Only one
 * foreground applet runs at a time. Arguments split on ASCII spaces. */
void kwm_command(struct terminal_window *term, char **envp)
{
    char *args[13];
    int n = 0;
    char *p = term->input;
    kwm_print(term, "$ ");
    kwm_print(term, p);
    newline(term);
    while (*p) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        if (n == 12) {
            kwm_print(term, "too many arguments\n");
            return;
        }
        args[n++] = p;
        while (*p && *p != ' ')
            p++;
        if (*p)
            *p++ = 0;
    }
    args[n] = 0;
    if (!n)
        return;
    if (!tr_strcmp(args[0], "clear")) {
        tr_memset((char *)term->lines, 0, sizeof(term->lines));
        term->row = 0;
    } else if (!tr_strcmp(args[0], "help")) {
        kwm_print(term, "pid id uname uptime free\necho cat grep pwd cd\nclear exit\n");
    } else if (tr_chdir(term->path)) {
        kwm_print(term, "cwd unavailable\n");
    } else if (!tr_strcmp(args[0], "cd")) {
        char next[256];
        if (n > 2 || tr_chdir(n == 2 ? args[1] : "/") || tr_getcwd(next, sizeof(next)) < 0)
            kwm_print(term, "cd failed\n");
        else
            tr_strcpy_checked(term->path, sizeof(term->path), next);
    } else if (!tr_strcmp(args[0], "pwd")) {
        kwm_print(term, term->path);
        newline(term);
    } else {
        external(term, args, envp);
    }
}

/* SPDX-License-Identifier: EUPL-1.2 */
#define _POSIX_C_SOURCE 200809L
#include "ksh.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static struct ksh_environment environment;
static struct ksh_plan plan;
static char source[KSH_INPUT + 1];
static int exiting;
static volatile sig_atomic_t interrupted;

static void on_interrupt(int signal_number)
{
    (void)signal_number;
    interrupted = 1;
}
static int report(const char *operation)
{
    fprintf(stderr, "ksh: %s: %s\n", operation, strerror(errno));
    return 1;
}
static int builtin(struct ksh_command *command, int *handled)
{
    char *name = command->args[0];
    char key[KSH_KEY];
    char path[4096];
    int i;
    *handled = 1;
    if (command->argc == 1 && strchr(name, '=')) {
        char *equal = strchr(name, '=');
        size_t length = (size_t)(equal - name);
        if (length >= sizeof(key)) return 2;
        memcpy(key, name, length); key[length] = 0;
        if (ksh_env_set(&environment, key, equal + 1)) {
            fputs("ksh: invalid assignment or environment capacity\n", stderr); return 2;
        }
        return 0;
    }
    if (!strcmp(name, "true")) return 0;
    if (!strcmp(name, "false")) return 1;
    if (!strcmp(name, "cd")) {
        const char *destination = command->argc == 1 ? ksh_env_get(&environment, "HOME") : command->args[1];
        if (command->argc > 2 || !destination) { fputs("ksh: cd: expected one path or HOME\n", stderr); return 2; }
        if (chdir(destination)) return report("cd");
        return 0;
    }
    if (!strcmp(name, "pwd")) {
        if (command->argc != 1) return 2;
        if (!getcwd(path, sizeof(path))) return report("pwd");
        return puts(path) == EOF ? report("pwd write") : 0;
    }
    if (!strcmp(name, "export")) {
        if (command->argc == 1) {
            for (i = 0; i < environment.count; i++)
                if (printf("%s=%s\n", environment.variables[i].key, environment.variables[i].value) < 0) return 1;
            return 0;
        }
        for (i = 1; i < command->argc; i++) {
            char *equal = strchr(command->args[i], '=');
            size_t n;
            if (!equal) {
                const char *value = ksh_env_get(&environment, command->args[i]);
                if (ksh_env_set(&environment, command->args[i], value ? value : "")) {
                    fputs("ksh: export: invalid name or environment capacity\n", stderr); return 2;
                }
                continue;
            }
            n = (size_t)(equal - command->args[i]);
            if (n >= sizeof(key)) return 2;
            memcpy(key, command->args[i], n); key[n] = 0;
            if (ksh_env_set(&environment, key, equal + 1)) { fputs("ksh: export: invalid variable or environment capacity\n", stderr); return 2; }
        }
        return 0;
    }
    if (!strcmp(name, "unset")) {
        for (i = 1; i < command->argc; i++) if (ksh_env_unset(&environment, command->args[i])) return 2;
        return 0;
    }
    if (!strcmp(name, "exit")) {
        long status = environment.status;
        if (command->argc > 2) return 2;
        if (command->argc == 2) {
            char *end;
            errno = 0;
            status = strtol(command->args[1], &end, 10);
            if (errno || *end || !command->args[1][0] || status < 0 || status > 255) {
                fputs("ksh: exit: expected status0..255\n", stderr); return 2;
            }
        }
        exiting = 1;
        return (int)status;
    }
    if (!strcmp(name, "help")) {
        puts("Trinitas ksh host reference: cd pwd export unset exit true false help\n"
             "External commands, | < > >> 2>, quotes and $variables; native Linux transport unavailable.");
        return 0;
    }
    *handled = 0;
    return 0;
}
static int redirect_one(const char *path, int descriptor, int flags)
{
    int fd;
    if (!path[0]) return 0;
    fd = open(path, flags, 0666);
    if (fd < 0) return report(path);
    if (fd != descriptor) {
        if (dup2(fd, descriptor) < 0) { int saved = errno; close(fd); errno = saved; return report("dup2"); }
        close(fd);
    }
    return 0;
}
static int redirects(struct ksh_command *command)
{
    return redirect_one(command->input, 0, O_RDONLY) ||
        redirect_one(command->output, 1, O_WRONLY | O_CREAT | (command->append ? O_APPEND : O_TRUNC)) ||
        redirect_one(command->error, 2, O_WRONLY | O_CREAT | O_TRUNC);
}
static void execute_external(struct ksh_command *command)
{
    char *argv[KSH_ARGS + 1];
    char *envp[KSH_ENV + 1];
    char values[KSH_ENV][KSH_KEY + KSH_VALUE + 1];
    char path[1024];
    const char *search;
    int i, permission_error = 0;
    for (i = 0; i < command->argc; i++) argv[i] = command->args[i];
    argv[command->argc] = NULL;
    for (i = 0; i < environment.count; i++) {
        snprintf(values[i], sizeof(values[i]), "%s=%s", environment.variables[i].key, environment.variables[i].value);
        envp[i] = values[i];
    }
    envp[environment.count] = NULL;
    if (strchr(argv[0], '/')) {
        execve(argv[0], argv, envp);
    } else {
        search = ksh_env_get(&environment, "PATH");
        if (!search) search = "/bin:/usr/bin";
        do {
            const char *end = strchr(search, ':');
            size_t n = end ? (size_t)(end - search) : strlen(search);
            if (n + strlen(argv[0]) + 2 < sizeof(path)) {
                if (n) { memcpy(path, search, n); path[n] = '/'; strcpy(path + n + 1, argv[0]); }
                else strcpy(path, argv[0]);
                execve(path, argv, envp);
                if (errno != ENOENT && errno != ENOTDIR) permission_error = errno;
            } else permission_error = ENAMETOOLONG;
            if (!end) break;
            search = end + 1;
        } while (1);
        errno = permission_error ? permission_error : ENOENT;
    }
    {
        int status = errno == ENOENT || errno == ENOTDIR ? 127 : 126;
        report(argv[0]);
        _exit(status);
    }
}
static int run_pipeline(int first, int last)
{
    pid_t pids[KSH_COMMANDS];
    int previous = -1, count = 0, i, final_status = 1;
    int saved[3] = {-1, -1, -1};
    if (first == last) {
        int handled, result;
        struct ksh_command *command = &plan.commands[first];
        /* Execute stateful builtins in the shell, restoring all redirected fds. */
        if (!strcmp(command->args[0], "cd") || !strcmp(command->args[0], "pwd") ||
            !strcmp(command->args[0], "export") || !strcmp(command->args[0], "unset") ||
            !strcmp(command->args[0], "exit") || !strcmp(command->args[0], "true") ||
            !strcmp(command->args[0], "false") || !strcmp(command->args[0], "help") ||
            (command->argc == 1 && strchr(command->args[0], '='))) {
            fflush(NULL);
            for (i = 0; i < 3; i++) {
                saved[i] = dup(i);
                if (saved[i] < 0) {
                    result = report("save descriptors");
                    while (--i >= 0) close(saved[i]);
                    return result;
                }
            }
            result = redirects(command) ? 1 : builtin(command, &handled);
            fflush(NULL);
            for (i = 0; i < 3; i++) {
                if (dup2(saved[i], i) < 0) result = report("restore descriptors");
                close(saved[i]);
            }
            return result;
        }
    }
    fflush(NULL);
    for (i = first; i <= last; i++) {
        int fds[2] = {-1, -1};
        pid_t pid;
        if (i != last && pipe(fds) < 0) { report("pipe"); goto failed; }
        pid = fork();
        if (pid < 0) {
            report("fork");
            if (fds[0] >= 0) { close(fds[0]); close(fds[1]); }
            goto failed;
        }
        if (pid == 0) {
            int handled, result;
            signal(SIGINT, SIG_DFL); signal(SIGQUIT, SIG_DFL); signal(SIGPIPE, SIG_DFL);
            if (previous >= 0 && dup2(previous, 0) < 0) _exit(126);
            if (fds[1] >= 0 && dup2(fds[1], 1) < 0) _exit(126);
            if (previous >= 0) close(previous);
            if (fds[0] >= 0) close(fds[0]);
            if (fds[1] >= 0) close(fds[1]);
            if (redirects(&plan.commands[i])) _exit(126);
            result = builtin(&plan.commands[i], &handled);
            if (handled) { fflush(NULL); _exit(result); }
            execute_external(&plan.commands[i]);
            _exit(126);
        }
        pids[count++] = pid;
        if (previous >= 0) close(previous);
        if (fds[1] >= 0) close(fds[1]);
        previous = fds[0];
    }
    if (previous >= 0) close(previous);
    for (i = 0; i < count; i++) {
        int status;
        pid_t result;
        do { result = waitpid(pids[i], &status, 0); } while (result < 0 && errno == EINTR);
        if (result < 0) { report("waitpid"); final_status = 1; }
        else if (i == count - 1) final_status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }
    return final_status;
failed:
    if (previous >= 0) close(previous);
    for (i = 0; i < count; i++) kill(pids[i], SIGKILL);
    for (i = 0; i < count; i++) while (waitpid(pids[i], NULL, 0) < 0 && errno == EINTR) { }
    return 1;
}
/* Expand each top-level list item after prior builtins update the environment. */
static int run_source(const char *text, int length)
{
    int begin = 0, at = 0, quote = 0, escaped = 0, comment = 0, boundary = 1;
    while (at <= length && !exiting) {
        char c = at == length ? 0 : text[at];
        int separator = !quote && !escaped && (c == ';' || c == '\n' || !c);
        if (comment) { separator = c == '\n' || !c; if (separator) comment = 0; }
        if (separator) {
            struct ksh_error error;
            int first;
            if (ksh_parse(text + begin, at - begin, &environment, &plan, &error)) {
                fprintf(stderr, "ksh:%d: %s\n", begin + error.position, error.message);
                environment.status = 2;
                return 2;
            }
            for (first = 0; first < plan.count && !exiting;) {
                int last = first;
                while (last + 1 < plan.count && plan.commands[last].pipe_next) last++;
                environment.status = run_pipeline(first, last);
                first = last + 1;
            }
            begin = at + 1;
            boundary = 1;
        } else if (!comment) {
            if (escaped) escaped = 0;
            else if (c == '\\' && quote != '\'') escaped = 1;
            else if (c == quote) quote = 0;
            else if (!quote && (c == '\'' || c == '"')) quote = c;
            else if (!quote && boundary && c == '#') comment = 1;
            boundary = c == ' ' || c == '\t' || c == '|';
        }
        at++;
    }
    if (quote || escaped) { fputs("ksh: unterminated input\n", stderr); environment.status = 2; }
    return (int)environment.status;
}
int main(int argc, char **argv)
{
    const char *keys[] = {"PATH", "HOME", "TERM", "USER"};
    struct sigaction action = {0};
    int i;
    ksh_env_init(&environment);
    for (i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++) {
        const char *value = getenv(keys[i]);
        if (value && ksh_env_set(&environment, keys[i], value)) {
            fprintf(stderr, "ksh: inherited %s exceeds native environment bounds\n", keys[i]); return 2;
        }
    }
    action.sa_handler = on_interrupt;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL)) return report("sigaction");
    if (argc == 3 && !strcmp(argv[1], "-c")) {
        size_t length = strlen(argv[2]);
        if (length > KSH_INPUT) { fputs("ksh: input capacity exceeded\n", stderr); return 2; }
        return run_source(argv[2], (int)length);
    }
    if (argc == 2 && !strcmp(argv[1], "--help")) {
        puts("usage: ksh [-c SCRIPT | FILE]\nTrinitas host execution reference; native parser is separately VM-tested."); return 0;
    }
    if (argc > 2) { fputs("usage: ksh [-c SCRIPT | FILE]\n", stderr); return 2; }
    if (argc == 2 || !isatty(0)) {
        FILE *file = argc == 2 ? fopen(argv[1], "r") : stdin;
        size_t length;
        if (!file) return report(argv[1]);
        length = fread(source, 1, sizeof(source), file);
        if (ferror(file)) { if (file != stdin) fclose(file); return report("read script"); }
        if (file != stdin) fclose(file);
        if (length > KSH_INPUT) { fputs("ksh: script capacity exceeded\n", stderr); return 2; }
        source[length] = 0;
        if (memchr(source, 0, length)) { fputs("ksh: embedded NUL\n", stderr); return 2; }
        return run_source(source, (int)length);
    }
    while (!exiting) {
        size_t length;
        interrupted = 0;
        fputs("ksh$ ", stderr);
        if (!fgets(source, sizeof(source), stdin)) {
            if (interrupted) { clearerr(stdin); fputc('\n', stderr); environment.status = 130; continue; }
            if (ferror(stdin)) return report("read console");
            break;
        }
        length = strlen(source);
        if (length == KSH_INPUT && source[length - 1] != '\n') {
            int c;
            while ((c = getchar()) != '\n' && c != EOF) { }
            fputs("ksh: input capacity exceeded\n", stderr); environment.status = 2; continue;
        }
        run_source(source, (int)length);
    }
    return (int)environment.status;
}

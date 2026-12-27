/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_storage.h"
#include "trlinux.h"

static int say(long fd, const char *text)
{
    long n = tr_strlen(text);
    return tr_write_all(&terminal.raw, fd, text, n) != n;
}

int ksh_path_error(const char *command, const char *path, long error)
{
    say(2, command);
    say(2, ": ");
    say(2, path);
    if (error == -TR_LINUX_ENOENT) say(2, ": no such file or directory\n");
    else if (error == -TR_LINUX_ENOTDIR) say(2, ": not a directory\n");
    else if (error == -TR_LINUX_EACCES) say(2, ": permission denied\n");
    else if (error == -TR_LINUX_EEXIST) say(2, ": file exists\n");
    else if (error == -TR_LINUX_EISDIR) say(2, ": is a directory\n");
    else if (error == -TR_LINUX_ENOTEMPTY) say(2, ": directory not empty\n");
    else if (error == -TR_LINUX_EXDEV) say(2, ": cross-filesystem move unavailable\n");
    else {
        char code[16];
        say(2, ": operation failed");
        if (error < 0 && tr_format_long(-error, code, 16) > 0) {
            say(2, " (errno ");
            say(2, code);
            say(2, ")");
        }
        say(2, "\n");
    }
    return 1;
}

/* Linux getcwd includes the terminating cell in the returned length. */
static int current_path(char *path)
{
    long n = tr_getcwd(path, K3_PATH_MAX);
    return n < 2 || n > K3_PATH_MAX || path[n - 1] ||
           tr_strnlen(path, n) != n - 1;
}

static int save_path(const char *key, const char *path)
{
    if (path && tr_strlen(path) + tr_strlen(key) + 1 < KU_APP_TEXT &&
        !ksh_env_set(&shell_env, key, path)) return 0;
    /* Never leave a stale directory in the environment. */
    ksh_env_unset(&shell_env, key);
    return 1;
}

int ksh_refresh_pwd(void)
{
    char *path = shell_path;
    return save_path("PWD", current_path(path) ? 0 : path);
}

int ksh_pwd(const struct ksh_command *cmd)
{
    char *path = shell_path;
    if (cmd->argc != 1 && (cmd->argc != 2 || tr_strcmp(cmd->args[1], "-P"))) {
        say(2, "usage: pwd [-P]\n");
        return 2;
    }
    if (current_path(path)) {
        say(2, "pwd: cannot read current directory\n");
        return 1;
    }
    return say(1, path) || say(1, "\n");
}

int ksh_cd(const struct ksh_command *cmd)
{
    char *path = shell_path;
    const char *target;
    int previous = 0;
    int index = 1;
    int old_error;
    long rc;
    if (cmd->argc > 1 && !tr_strcmp(cmd->args[1], "--")) index++;
    if (cmd->argc > index + 1) {
        say(2, "usage: cd [--] [directory | -]\n");
        return 2;
    }
    if (cmd->argc == index) target = ksh_env_get(&shell_env, "HOME");
    else if (!tr_strcmp(cmd->args[index], "-")) {
        previous = 1;
        target = ksh_env_get(&shell_env, "OLDPWD");
    } else target = cmd->args[index];
    if (!target) {
        say(2, previous ? "cd: OLDPWD not set\n" : "cd: HOME not set\n");
        return 1;
    }

    old_error = current_path(path);
    rc = tr_chdir(target);
    if (rc < 0) return ksh_path_error("cd", target, rc);
    if (save_path("OLDPWD", old_error ? 0 : path))
        say(2, "cd: changed directory, cannot save OLDPWD\n");
    if (current_path(path)) {
        ksh_env_unset(&shell_env, "PWD");
        say(2, "cd: changed directory, cannot read current path\n");
        return 1;
    }
    if (save_path("PWD", path))
        say(2, "cd: changed directory, cannot save PWD\n");
    return previous && (say(1, path) || say(1, "\n"));
}

struct list_options {
    int hidden;
    int dots;
    int slash;
    int details;
    int self;
};

/* Walk entire batches. d_off is an opaque cookie, never an array index. */
static int entries(char *records, long size, const struct list_options *opts,
                   long fd, const char *path)
{
    long pos = 0;
    while (pos < size) {
        char *entry = records + pos;
        long length;
        long room;
        long n;
        char *name;
        if (size - pos < K3_DIRENT_NAME + 3) return 1;
        length = entry[K3_DIRENT_RECLEN];
        if (length < K3_DIRENT_NAME + 3 || length > size - pos) return 1;
        pos += length;
        name = entry + K3_DIRENT_NAME;
        room = length - K3_DIRENT_NAME - 1;
        n = tr_strnlen(name, room);
        if (n <= 0 || n == room) return 1;
        if (*name == '.' && !opts->hidden) continue;
        if (!opts->dots && (!tr_strcmp(name, ".") || !tr_strcmp(name, ".."))) continue;
        for (long i = 0; i < n; i++) if (name[i] == '/') return 1;
        if (opts->details) {
            struct tr_stat st;
            long rc = tr_stat_at(fd, name, TR_AT_SYMLINK_NOFOLLOW, &st);
            if (rc < 0) return ksh_path_error("ls", name, rc);
            if (ksh_long_entry(&st, path, name, opts->slash)) return 1;
            continue;
        }
        for (long i = 0; i < n; i++) {
            if (name[i] < 32 || name[i] == 127) name[i] = '?';
        }
        if (say(1, name)) return 1;
        if (opts->slash && entry[length - 1] == K3_DT_DIR && say(1, "/")) return 1;
        if (say(1, "\n")) return 1;
    }
    return 0;
}

static int list_path(const char *path, const struct list_options *opts)
{
    char records[729];
    long fd;
    int result = 0;
    int first = 1;
    if (opts->details || opts->self) {
        struct tr_stat st;
        long rc = tr_stat_at(TR_AT_FDCWD, path, TR_AT_SYMLINK_NOFOLLOW, &st);
        if (rc < 0) return ksh_path_error("ls", path, rc);
        if (opts->self || st.mode / 4096 != TR_DT_DIR) {
            if (opts->details) return ksh_long_entry(&st, 0, path, opts->slash);
            if (say(1, path)) return 1;
            if (opts->slash && st.mode / 4096 == TR_DT_DIR && say(1, "/")) return 1;
            return say(1, "\n");
        }
    }
    fd = tr_open_input(0, path);
    if (fd < 0) return ksh_path_error("ls", path, fd);
    for (;;) {
        long n = tr_getdents(fd, records, sizeof(records));
        if (!n) break;
        if (n == -TR_LINUX_ENOTDIR && first && !opts->details) {
            result = say(1, path) || say(1, "\n");
            break;
        }
        if (n < 0 || n > (long)sizeof(records)) {
            result = ksh_path_error("ls", path, n);
            break;
        }
        result = entries(records, n, opts, fd, path);
        if (result) break;
        first = 0;
    }
    if (tr_close_input(0, fd)) return ksh_path_error("ls", path, 0);
    return result;
}

int ksh_ls(const struct ksh_command *cmd)
{
    struct list_options opts = { 0 };
    int i = 1;
    int result = 0;
    int first;
    while (i < cmd->argc) {
        const char *arg = cmd->args[i];
        if (*arg != '-' || !arg[1]) break;
        i++;
        if (!tr_strcmp(arg, "--")) break;
        for (int j = 1; arg[j]; j++) {
            if (arg[j] == 'a') opts.hidden = opts.dots = 1;
            else if (arg[j] == 'A') opts.hidden = 1;
            else if (arg[j] == 'p') opts.slash = 1;
            else if (arg[j] == 'l') opts.details = 1;
            else if (arg[j] == 'd') opts.self = 1;
            else if (arg[j] != '1') {
                say(2, "usage: ls [-aA1dlp] [--] [path ...]\n");
                return 2;
            }
        }
    }
    if (i == cmd->argc) return list_path(".", &opts);
    first = i;
    for (; i < cmd->argc; i++) {
        const char *path = cmd->args[i];
        if (!opts.self && cmd->argc - first > 1) {
            if (i != first && say(1, "\n")) return 1;
            if (say(1, path) || say(1, ":\n")) return 1;
        }
        if (list_path(path, &opts)) result = 1;
    }
    return result;
}

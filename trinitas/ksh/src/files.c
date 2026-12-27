/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_storage.h"
#include "trlinux.h"

static int error_text(const char *cmd, const char *text, int status)
{
    tr_write_all(&terminal.raw, 2, cmd, tr_strlen(cmd));
    tr_write_all(&terminal.raw, 2, text, tr_strlen(text));
    return status;
}

static long make_directory(const char *path, int parents)
{
    char part[KSH_WORD];
    struct tr_stat st;
    int component = 0;
    if (!parents || !*path) return tr_mkdir(path, 0777);
    for (int i = 0; ; i++) {
        long rc;
        part[i] = path[i];
        if (path[i] != '/' && path[i]) continue;
        if (i && path[i - 1] != '/') {
            part[i] = 0;
            rc = tr_mkdir(part, 0777);
            if (rc == -TR_LINUX_EEXIST) {
                rc = tr_stat_at(TR_AT_FDCWD, part, 0, &st);
                if (!rc && st.mode / 4096 != TR_DT_DIR) rc = -TR_LINUX_ENOTDIR;
            }
            if (rc < 0) return rc;
            component = 1;
            part[i] = path[i];
        }
        if (!path[i]) break;
    }
    /* A path consisting only of slashes still has to resolve to the root. */
    if (!component) return tr_stat_at(TR_AT_FDCWD, path, 0, &st);
    return 0;
}

static long touch(const char *path, int no_create)
{
    long rc = tr_touch_now(TR_AT_FDCWD, path);
    long fd;
    if (rc != -TR_LINUX_ENOENT) return rc;
    if (no_create) return 0;
    fd = tr_open(path, TR_O_WRONLY + TR_O_CREAT + TR_O_NONBLOCK, 0666);
    if (fd < 0) return fd;
    /* Use the opened file even if another task won the creation race. */
    rc = tr_touch_now(fd, 0);
    long closed = tr_close_input(0, fd);
    return rc < 0 ? rc : closed;
}

static long remove_path(const char *path, int force, int empty_dirs)
{
    long rc = tr_unlink(path);
    if (empty_dirs && rc == -TR_LINUX_EISDIR) rc = tr_rmdir(path);
    return force && rc == -TR_LINUX_ENOENT ? 0 : rc;
}

static int copy_file(const char *src, const char *dst)
{
    struct tr_stat source, target;
    char buffer[729];
    long in = tr_open(src, TR_O_NONBLOCK, 0);
    long out = -1;
    int status = 0;
    long rc;
    if (in < 0) return ksh_path_error("cp", src, in);
    rc = tr_stat_at(in, 0, TR_AT_EMPTY_PATH, &source);
    if (rc < 0) {
        status = ksh_path_error("cp", src, rc);
        goto done;
    }
    if (source.mode / 4096 != TR_DT_REG) {
        status = error_text("cp", ": source must be a regular file\n", 1);
        goto done;
    }

    /* Never truncate by name. Verify the actual opened inode first. */
    out = tr_open(dst, TR_O_WRONLY + TR_O_CREAT + TR_O_NOFOLLOW + TR_O_NONBLOCK,
                  source.mode % 512);
    if (out < 0) {
        status = ksh_path_error("cp", dst, out);
        goto done;
    }
    rc = tr_stat_at(out, 0, TR_AT_EMPTY_PATH, &target);
    if (rc < 0) {
        status = ksh_path_error("cp", dst, rc);
        goto done;
    }
    if (target.mode / 4096 != TR_DT_REG) {
        status = error_text("cp", ": destination must be a regular file\n", 1);
        goto done;
    }
    if (tr_same_file(&source, &target)) {
        status = error_text("cp", ": source and destination are the same file\n", 1);
        goto done;
    }
    rc = tr_ftruncate(out, 0);
    if (rc < 0) {
        status = ksh_path_error("cp", dst, rc);
        goto done;
    }
    for (;;) {
        long count = tr_read(&terminal.raw, in, buffer, sizeof(buffer));
        if (!count) break;
        if (count < 0) {
            status = ksh_path_error("cp", src, count);
            break;
        }
        rc = tr_write_all(&terminal.raw, out, buffer, count);
        if (rc != count) {
            status = ksh_path_error("cp", dst, rc);
            break;
        }
    }
done:
    if (out >= 0 && tr_close_input(0, out))
        status = error_text("cp", ": cannot close destination\n", 1);
    if (tr_close_input(0, in)) status = error_text("cp", ": cannot close source\n", 1);
    return status;
}

/* Both arguments are parser words, so two words and a slash suffice. */
static int child_path(char *out, const char *dir, const char *src)
{
    long last = tr_strlen(src);
    long n = tr_strlen(dir);
    long start;
    while (last && src[last - 1] == '/') last--;
    if (!last || !n) return 1;
    start = last;
    while (start && src[start - 1] != '/') start--;
    tr_memcpy(out, dir, n);
    if (dir[n - 1] != '/') out[n++] = '/';
    tr_memcpy(out + n, src + start, last - start);
    out[n + last - start] = 0;
    return 0;
}

static int transfer(const struct ksh_command *cmd, int first, int move)
{
    const char *name = cmd->args[0];
    const char *dest = cmd->args[cmd->argc - 1];
    struct tr_stat st;
    int status = 0;
    long rc = tr_stat_at(TR_AT_FDCWD, dest, 0, &st);
    int directory = !rc && st.mode / 4096 == TR_DT_DIR;
    if (rc < 0 && rc != -TR_LINUX_ENOENT) return ksh_path_error(name, dest, rc);
    if (!directory && cmd->argc - first > 2)
        return error_text(name, ": multiple sources require a directory\n", 1);
    for (int i = first; i < cmd->argc - 1; i++) {
        char child[2 * KSH_WORD + 1];
        const char *src = cmd->args[i];
        const char *path = dest;
        if (directory) {
            if (child_path(child, dest, src)) {
                status = error_text(name, ": invalid source name\n", 1);
                continue;
            }
            path = child;
        }
        if (move) {
            rc = tr_rename(src, path);
            if (rc < 0) status = ksh_path_error(name, src, rc);
        } else if (copy_file(src, path)) status = 1;
    }
    return status;
}

int ksh_files(const struct ksh_command *cmd)
{
    const char *name = cmd->args[0];
    int mkdir = !tr_strcmp(name, "mkdir");
    int stamp = !tr_strcmp(name, "touch");
    int remove = !tr_strcmp(name, "rm");
    int option = 0, empty_dirs = 0, status = 0;
    int i = 1;
    while (i < cmd->argc) {
        const char *arg = cmd->args[i];
        if (*arg != '-' || !arg[1]) break;
        i++;
        if (!tr_strcmp(arg, "--")) break;
        for (int j = 1; arg[j]; j++) {
            if ((mkdir && arg[j] == 'p') || (stamp && arg[j] == 'c') ||
                (remove && arg[j] == 'f')) option = 1;
            else if (remove && arg[j] == 'd') empty_dirs = 1;
            else return error_text(name, ": unsupported option\n", 2);
        }
    }
    if (!mkdir && !stamp && !remove) {
        if (cmd->argc - i < 2) return error_text(name, ": expected source and destination\n", 2);
        return transfer(cmd, i, !tr_strcmp(name, "mv"));
    }
    if (i == cmd->argc && !(remove && option))
        return error_text(name, ": missing operand\n", 2);
    for (; i < cmd->argc; i++) {
        const char *path = cmd->args[i];
        long rc;
        if (mkdir) rc = make_directory(path, option);
        else if (stamp) rc = touch(path, option);
        else rc = remove_path(path, option, empty_dirs);
        if (rc < 0) status = ksh_path_error(name, path, rc);
    }
    return status;
}

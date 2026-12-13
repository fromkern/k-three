/* SPDX-License-Identifier: EUPL-1.2 */
/* Host POSIX reference adapter. This file is never used by native builds. */
#define _POSIX_C_SOURCE 200809L
#include "kutils.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
extern char **environ;
static struct ku_workspace workspace;
struct file_stream { FILE *input; FILE *output; };
static int read_character(void *context, char *character)
{
    struct file_stream *s = context;
    int c = fgetc(s->input);
    if (c == EOF) return ferror(s->input) ? -1 : 0;
    *character = (char)c;
    return 1;
}
static int write_character(void *context, char character)
{
    struct file_stream *s = context;
    return fputc((unsigned char)character, s->output) == EOF ? -1 : 0;
}
static int diagnose(const char *command, const char *path)
{
    fprintf(stderr, "%s: %s: %s\n", command, path, strerror(errno));
    return 1;
}
static int stream_command(const char *command, int argc, char **argv)
{
    int operation = KU_CAT, at = 0, status = 0, matched = 0;
    long count = 10;
    const char *pattern = "";
    if (!strcmp(command, "head")) operation = KU_HEAD;
    if (!strcmp(command, "tail")) operation = KU_TAIL;
    if (!strcmp(command, "grep")) operation = KU_GREP;
    if (!strcmp(command, "wc")) operation = KU_WC;
    if ((operation == KU_HEAD || operation == KU_TAIL) && argc && !strcmp(argv[0], "-n")) {
        if (argc < 2 || ku_parse_count(argv[1], &count)) {
            fputs("kutils: -n requires a nonnegative T27 integer\n", stderr); return 2;
        }
        at = 2;
    }
    if (operation == KU_GREP) {
        if (at < argc && !strcmp(argv[at], "-F")) at++;
        if (at >= argc) { fputs("grep: literal pattern required\n", stderr); return 2; }
        pattern = argv[at++];
    }
    if (at < argc && !strcmp(argv[at], "--")) at++;
    do {
        const char *path = at < argc ? argv[at] : "-";
        struct file_stream files;
        struct ku_stream stream;
        struct ku_stats stats;
        int result;
        files.input = !strcmp(path, "-") ? stdin : fopen(path, "rb");
        files.output = stdout;
        if (!files.input) { status = diagnose(command, path); at++; continue; }
        stream.read = read_character; stream.write = write_character; stream.context = &files;
        result = ku_text(&stream, &workspace, operation, count, pattern, &stats);
        if (files.input != stdin && fclose(files.input)) { diagnose(command, path); status = 1; }
        if (result < 0) {
            fprintf(stderr, "%s: %s: %s\n", command, path,
                    result == KU_LIMIT ? "bounded text capacity exceeded" : "input/output error");
            status = 1;
        } else if (operation == KU_WC) {
            if (printf("%ld %ld %ld%s%s\n", stats.lines, stats.words, stats.characters,
                       !strcmp(path, "-") ? "" : " ", !strcmp(path, "-") ? "" : path) < 0) status = 1;
        }
        if (stats.matches) matched = 1;
        at++;
    } while (at < argc);
    if (operation == KU_GREP && !status && !matched) return 1;
    return operation == KU_GREP && status ? 2 : status;
}
static int list_path(const char *path, int all)
{
    struct stat st;
    DIR *directory;
    struct dirent *entry;
    int status = 0;
    if (stat(path, &st)) return diagnose("ls", path);
    if (!S_ISDIR(st.st_mode)) return puts(path) == EOF;
    directory = opendir(path);
    if (!directory) return diagnose("ls", path);
    errno = 0;
    while ((entry = readdir(directory)) != NULL) {
        if ((all || entry->d_name[0] != '.') && puts(entry->d_name) == EOF) status = 1;
        errno = 0;
    }
    if (errno) status = diagnose("ls", path);
    if (closedir(directory)) status = diagnose("ls", path);
    return status;
}
static int copy_file(const char *source, const char *destination)
{
    FILE *input, *output;
    struct stat source_stat, destination_stat;
    char buffer[4096];
    size_t n;
    int status = 0;
    if (stat(source, &source_stat)) return diagnose("cp", source);
    if (S_ISDIR(source_stat.st_mode)) { errno = EISDIR; return diagnose("cp", source); }
    if (!stat(destination, &destination_stat) && source_stat.st_dev == destination_stat.st_dev &&
        source_stat.st_ino == destination_stat.st_ino) {
        fputs("cp: source and destination are the same file\n", stderr); return 1;
    }
    input = fopen(source, "rb");
    if (!input) return diagnose("cp", source);
    output = fopen(destination, "wb");
    if (!output) { status = diagnose("cp", destination); fclose(input); return status; }
    while ((n = fread(buffer, 1, sizeof(buffer), input)) != 0) {
        if (fwrite(buffer, 1, n, output) != n) { status = diagnose("cp", destination); break; }
    }
    if (ferror(input)) status = diagnose("cp", source);
    if (fclose(input)) status = diagnose("cp", source);
    if (fclose(output)) status = diagnose("cp", destination);
    return status;
}
static int dispatch(const char *command, int argc, char **argv)
{
    int i, status = 0;
    if (!strcmp(command, "true")) return 0;
    if (!strcmp(command, "false")) return 1;
    if (!strcmp(command, "echo")) {
        int newline = 1;
        i = 0;
        if (argc && !strcmp(argv[0], "-n")) { newline = 0; i++; }
        for (; i < argc; i++) {
            if (i > (newline ? 0 : 1) && putchar(' ') == EOF) return 1;
            if (fputs(argv[i], stdout) == EOF) return 1;
        }
        return newline && putchar('\n') == EOF;
    }
    if (!strcmp(command, "cat") || !strcmp(command, "head") || !strcmp(command, "tail") ||
        !strcmp(command, "grep") || !strcmp(command, "wc")) return stream_command(command, argc, argv);
    if (!strcmp(command, "pwd")) {
        char path[4096];
        if (argc) return 2;
        if (!getcwd(path, sizeof(path))) return diagnose("pwd", ".");
        return puts(path) == EOF;
    }
    if (!strcmp(command, "ls")) {
        int at = 0, all = 0;
        if (argc && !strcmp(argv[0], "-a")) { all = 1; at++; }
        if (at == argc) return list_path(".", all);
        for (; at < argc; at++) if (list_path(argv[at], all)) status = 1;
        return status;
    }
    if (!strcmp(command, "mkdir") || !strcmp(command, "rm") || !strcmp(command, "touch")) {
        int at = 0, force = 0;
        if (!strcmp(command, "rm") && argc && !strcmp(argv[0], "-f")) { force = 1; at++; }
        if (at < argc && !strcmp(argv[at], "--")) at++;
        if (at == argc) return force ? 0 : 2;
        for (; at < argc; at++) {
            int result;
            if (!strcmp(command, "mkdir")) result = mkdir(argv[at], 0777);
            else if (!strcmp(command, "rm")) result = unlink(argv[at]);
            else {
                int fd = open(argv[at], O_WRONLY | O_CREAT, 0666);
                result = fd < 0 ? -1 : close(fd);
                if (!result) result = utime(argv[at], NULL);
            }
            if (result && !(force && errno == ENOENT)) status = diagnose(command, argv[at]);
        }
        return status;
    }
    if (!strcmp(command, "cp") || !strcmp(command, "mv")) {
        if (argc != 2) return 2;
        if (!strcmp(command, "cp")) return copy_file(argv[0], argv[1]);
        return rename(argv[0], argv[1]) ? diagnose("mv", argv[0]) : 0;
    }
    if (!strcmp(command, "env")) {
        if (argc) { fputs("env: command execution and assignments unavailable in this minimal adapter\n", stderr); return 2; }
        for (i = 0; environ[i]; i++) if (puts(environ[i]) == EOF) return 1;
        return 0;
    }
    if (!strcmp(command, "uname")) {
        struct utsname name;
        if (argc > 1 || (argc && strcmp(argv[0], "-a"))) return 2;
        if (uname(&name)) return diagnose("uname", "kernel");
        return (argc ? printf("%s %s %s %s %s\n", name.sysname, name.nodename,
                              name.release, name.version, name.machine) : puts(name.sysname)) < 0;
    }
    if (!strcmp(command, "sleep")) {
        long count;
        struct timespec delay;
        if (argc != 1 || ku_parse_count(argv[0], &count)) return 2;
        delay.tv_sec = (time_t)count; delay.tv_nsec = 0;
        if ((long)delay.tv_sec != count) return 2;
        while (nanosleep(&delay, &delay)) if (errno != EINTR) return diagnose("sleep", argv[0]);
        return 0;
    }
    if (!strcmp(command, "clear")) {
        if (argc) return 2;
        return fputs("\033[2J\033[H", stdout) == EOF;
    }
    fprintf(stderr, "kutils: unknown utility: %s\n", command);
    return 2;
}
int main(int argc, char **argv)
{
    const char *command = strrchr(argv[0], '/');
    int status;
    command = command ? command + 1 : argv[0];
    if (!strcmp(command, "kutils") || !strcmp(command, "kutils-sanitize")) {
        if (argc < 2) {
            fputs("kutils: host reference multicall\nls cat echo pwd mkdir rm cp mv touch head tail grep wc env uname sleep clear true false\n", stderr);
            return 2;
        }
        command = argv[1]; argv++; argc--;
    }
    status = dispatch(command, argc - 1, argv + 1);
    if (fflush(stdout) == EOF) status = 1;
    return status;
}

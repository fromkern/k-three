/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_app.h"
struct ku_bridge {
    const struct ku_platform *platform;
    long descriptor;
    long next, length;
    char input[81];
};
static int output(const struct ku_platform *p, long fd, const char *text)
{
    long n = tr_strnlen(text, KU_APP_TEXT);
    if (n == KU_APP_TEXT) return -1;
    return tr_write_all(&p->io, fd, text, n) == n ? 0 : -1;
}
static int diagnostic(const struct ku_platform *p, const char *message, int status)
{
    if (p && p->io.write) output(p, 2, message);
    return status;
}
static int read_character(void *context, char *c)
{
    struct ku_bridge *b = context;
    /* Only read ahead on files opened by this applet. A command such as
     * head must leave subsequent console input for the shell. */
    if (!b->descriptor) {
        long result = tr_read(&b->platform->io, 0, c, 1);
        return result < 0 ? -1 : (int)result;
    }
    if (b->next == b->length) {
        b->length = tr_read(&b->platform->io, b->descriptor, b->input, sizeof(b->input));
        if (b->length <= 0) return b->length < 0 ? -1 : 0;
        b->next = 0;
    }
    *c = b->input[b->next++];
    return 1;
}
static int write_character(void *context, char c)
{
    struct ku_bridge *b = context;
    return tr_write_all(&b->platform->io, 1, &c, 1) == 1 ? 0 : -1;
}
static int number(const struct ku_platform *p, long value)
{
    char text[27];
    if (tr_format_long(value, text, 27) < 0) return -1;
    return output(p, 1, text);
}
static int counts(const struct ku_platform *p, const struct ku_stats *stats,
                   const char *path)
{
    if (number(p, stats->lines) || output(p, 1, " ") ||
        number(p, stats->words) || output(p, 1, " ") ||
        number(p, stats->characters)) return -1;
    if (path && (output(p, 1, " ") || output(p, 1, path))) return -1;
    return output(p, 1, "\n");
}
static int streams(const char *name, int argc, char **argv,
                    const struct ku_platform *p, struct ku_workspace *workspace)
{
    int operation = KU_CAT, at = 1, status = 0, matched = 0, literal_paths = 0;
    long count = 10;
    const char *pattern = "";
    if (!tr_strcmp(name, "head")) operation = KU_HEAD;
    if (!tr_strcmp(name, "tail")) operation = KU_TAIL;
    if (!tr_strcmp(name, "grep")) operation = KU_GREP;
    if (!tr_strcmp(name, "wc")) operation = KU_WC;
    if (!p->io.read || !p->io.write)
        return diagnostic(p, "kutils: stream adapter unavailable\n", KU_APP_UNAVAILABLE);
    if ((operation == KU_HEAD || operation == KU_TAIL) && at < argc &&
        !tr_strcmp(argv[at], "-n")) {
        at++;
        if (at >= argc || ku_parse_count(argv[at++], &count))
            return diagnostic(p, "kutils: invalid T27 line count\n", 2);
    }
    if (operation == KU_GREP) {
        if (at < argc && !tr_strcmp(argv[at], "-F")) at++;
        if (at < argc && !tr_strcmp(argv[at], "--")) at++;
        if (at >= argc) return diagnostic(p, "kutils: grep pattern required\n", 2);
        pattern = argv[at++];
    }
    if (at < argc && !tr_strcmp(argv[at], "--")) { at++; literal_paths = 1; }
    do {
        struct ku_bridge bridge;
        struct ku_stream stream;
        struct ku_stats stats;
        const char *path = at < argc ? argv[at] : 0;
        int close_needed = path && tr_strcmp(path, "-");
        int result;
        bridge.platform = p;
        bridge.descriptor = 0;
        bridge.next = 0;
        bridge.length = 0;
        if (path && !literal_paths && path[0] == '-' && tr_strcmp(path, "-"))
            return diagnostic(p, "kutils: unsupported option\n", 2);
        if (close_needed) {
            if (!p->open_input || !p->close_input)
                return diagnostic(p, "kutils: file adapter unavailable\n", KU_APP_UNAVAILABLE);
            bridge.descriptor = p->open_input(p->file_context, path);
            if (bridge.descriptor < 0 || bridge.descriptor > TR_WORD_MAX) {
                diagnostic(p, "kutils: input open failed\n", 1);
                status = operation == KU_GREP ? 2 : 1;
                at++;
                continue;
            }
        }
        stream.read = read_character;
        stream.write = write_character;
        stream.context = &bridge;
        result = ku_text(&stream, workspace, operation, count, pattern, &stats);
        if (close_needed && p->close_input(p->file_context, bridge.descriptor) < 0)
            result = KU_IO_ERROR;
        if (result < 0) {
            diagnostic(p, result == KU_LIMIT ? "kutils: stream capacity exceeded\n" :
                        "kutils: stream operation failed\n", 1);
            status = operation == KU_GREP ? 2 : 1;
        } else {
            if (stats.matches) matched = 1;
            if (operation == KU_WC && counts(p, &stats, path)) status = 1;
        }
        at++;
    } while (at < argc);
    if (operation == KU_GREP && !status && !matched) return 1;
    return status;
}
int ku_app(int argc, char **argv, char **envp,
            const struct ku_platform *p, struct ku_workspace *workspace)
{
    int i, start = 1, newline = 1;
    const char *name;
    if (!p || !workspace || argc < 1 || argc > KU_APP_ARGS || !argv || !envp)
        return diagnostic(p, "kutils: invalid entry arguments\n", 2);
    for (i = 0; i < argc; i++) {
        if (!argv[i] || tr_strnlen(argv[i], KU_APP_TEXT) == KU_APP_TEXT)
            return diagnostic(p, "kutils: oversized or missing argument\n", 2);
    }
    if (argv[argc]) return diagnostic(p, "kutils: unterminated argv\n", 2);
    for (i = 0; i <= KU_APP_ENV && envp[i]; i++) {
        if (tr_strnlen(envp[i], KU_APP_TEXT) == KU_APP_TEXT)
            return diagnostic(p, "kutils: oversized environment entry\n", 2);
    }
    if (i > KU_APP_ENV) return diagnostic(p, "kutils: environment capacity exceeded\n", 2);
    name = argv[0];
    for (i = 0; argv[0][i]; i++) if (argv[0][i] == '/') name = argv[0] + i + 1;
    if (!tr_strcmp(name, "kutils")) {
        if (argc < 2) return diagnostic(p, "kutils: applet required\n", 2);
        argv++;
        argc--;
        name = argv[0];
    }
    if (!tr_strcmp(name, "true")) return 0;
    if (!tr_strcmp(name, "false")) return 1;
    if (!p->io.write)
        return diagnostic(p, "kutils: output adapter unavailable\n", KU_APP_UNAVAILABLE);
    if (!tr_strcmp(name, "echo")) {
        if (argc > 1 && !tr_strcmp(argv[1], "-n")) { newline = 0; start = 2; }
        for (i = start; i < argc; i++) {
            if ((i > start && output(p, 1, " ")) || output(p, 1, argv[i])) return 1;
        }
        return newline && output(p, 1, "\n") ? 1 : 0;
    }
    if (!tr_strcmp(name, "clear")) {
        if (argc != 1) return diagnostic(p, "kutils: clear takes no arguments\n", 2);
        return output(p, 1, "\033[2J\033[H") ? 1 : 0;
    }
    if (!tr_strcmp(name, "env")) {
        if (argc != 1) return diagnostic(p, "kutils: env assignments/execution unavailable\n", 2);
        for (i = 0; envp[i]; i++)
            if (output(p, 1, envp[i]) || output(p, 1, "\n")) return 1;
        return 0;
    }
    if (!tr_strcmp(name, "cat") || !tr_strcmp(name, "head") ||
        !tr_strcmp(name, "tail") || !tr_strcmp(name, "grep") || !tr_strcmp(name, "wc"))
        return streams(name, argc, argv, p, workspace);
    return diagnostic(p, "kutils: native applet unavailable\n", KU_APP_UNAVAILABLE);
}

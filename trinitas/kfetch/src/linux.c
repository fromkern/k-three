/* SPDX-License-Identifier: EUPL-1.2 */
#include "kfetch.h"
#include "trlinux.h"

#define USAGE "usage: kfetch [--plain | --help]\n"
#define RELEASE_LIMIT 512
#define DISPLAY_LIMIT 1024

struct display {
    char text[DISPLAY_LIMIT];
    long used;
    int plain;
};

static int report(const struct tr_io *io, const char *message)
{
    tr_write_all(io, 2, message, tr_strlen(message));
    return 1;
}

/* Accept a complete, printable NAME line from the guest's os-release.
 * Never interpret shell expansions or relay terminal control characters. */
static const char *os_name(const struct tr_io *io, char *data)
{
    long fd = tr_open_input(io->context, "/etc/os-release");
    long size = 0;
    long start = 0;
    long n = 0;
    if (fd < 0) return 0;
    while (size < RELEASE_LIMIT) {
        n = tr_read(io, fd, data + size, RELEASE_LIMIT - size);
        if (n <= 0) break;
        size += n;
    }
    if (tr_close_input(io->context, fd) || n < 0) return 0;
    while (start < size) {
        long end = start;
        while (end < size && data[end] != '\n') end++;
        if (end == RELEASE_LIMIT) break;
        if (end - start >= 5 && !tr_strncmp(data + start, "NAME=", 5)) {
            long i;
            start += 5;
            if (end > start && data[end - 1] == '\r') end--;
            if (start < end && (data[start] == '"' || data[start] == '\'')) {
                if (end - start < 2 || data[end - 1] != data[start]) return 0;
                start++;
                end--;
            }
            if (start == end || end - start > 64) return 0;
            for (i = start; i < end; i++)
                if (data[i] < 32 || data[i] > 126) return 0;
            data[end] = 0;
            return data + start;
        }
        start = end + 1;
    }
    return 0;
}

static void add(struct display *out, const char *value)
{
    long n = tr_strlen(value);
    if (out->used < 0 || n > DISPLAY_LIMIT - out->used) {
        out->used = -1;
        return;
    }
    tr_memcpy(out->text + out->used, value, n);
    out->used += n;
}

static void number(struct display *out, long value)
{
    char text[16];
    if (tr_format_long(value, text, 16) < 0) out->used = -1;
    else add(out, text);
}

static void field(struct display *out, const char *art, const char *label)
{
    if (out->used > 0) add(out, "\n");
    if (!out->plain) {
        add(out, "\033[1;36m");
        add(out, art);
    }
    add(out, label);
    if (!out->plain) add(out, "\033[0m");
    add(out, "  ");
}

static void uptime(struct display *out, long seconds)
{
    if (seconds >= 86400) {
        number(out, seconds / 86400);
        add(out, "d ");
    }
    if (seconds >= 3600) {
        number(out, seconds / 3600 % 24);
        add(out, "h ");
    }
    if (seconds >= 60) {
        number(out, seconds / 60 % 60);
        add(out, "m ");
    }
    number(out, seconds % 60);
    add(out, "s");
}

static void load(struct display *out, unsigned long raw)
{
    /* Linux SI_LOAD_SHIFT defines a numeric scale, not a T27 shift. */
    long fraction = (raw % TR_LOAD_UNIT) * 100 / TR_LOAD_UNIT;
    number(out, raw / TR_LOAD_UNIT);
    add(out, fraction < 10 ? ".0" : ".");
    number(out, fraction);
}

static int valid_uts(const char *text)
{
    int i;
    for (i = 0; i < 65; i++) {
        if (!text[i]) return i > 0;
        if (text[i] < 32 || text[i] > 126) return 0;
    }
    return 0;
}

int kfetch_run(const struct tr_io *io, int argc, const char *option, int plain)
{
    struct tr_utsname uts;
    struct tr_sysinfo info;
    struct display out;
    char release[RELEASE_LIMIT];
    const char *os;
    long pid;
    int i;

    if (argc == 2 && !tr_strcmp(option, "--help"))
        return tr_write_all(io, 1, USAGE, tr_strlen(USAGE)) < 0;
    if (argc == 2 && !tr_strcmp(option, "--plain")) plain = 1;
    else if (argc != 1) {
        report(io, USAGE);
        return 2;
    }

    if (tr_uname(&uts) || !valid_uts(uts.sysname) ||
        !valid_uts(uts.release) || !valid_uts(uts.machine))
        return report(io, "kfetch: cannot read uname\n");
    if (tr_sysinfo(&info) || info.uptime < 0 || !info.mem_unit ||
        info.freeram > info.totalram || info.totalram > TR_WORD_MAX / info.mem_unit)
        return report(io, "kfetch: cannot read sysinfo\n");
    pid = tr_getpid();
    if (pid < 1) return report(io, "kfetch: cannot read PID\n");
    os = os_name(io, release);
    if (!os) return report(io, "kfetch: cannot read NAME from /etc/os-release\n");

    out.used = 0;
    out.plain = plain;
    field(&out, "  ##    ##  ######     ", "OS     ");
    add(&out, os);
    field(&out, "  ##   ##        ##    ", "Kernel ");
    add(&out, uts.sysname);
    add(&out, " ");
    add(&out, uts.release);
    field(&out, "  ##  ##         ##    ", "Machine");
    add(&out, uts.machine);
    field(&out, "  #####       ####     ", "Shell  ");
    add(&out, "ksh (PID ");
    number(&out, pid);
    add(&out, ")");
    field(&out, "  ##  ##         ##    ", "Uptime ");
    uptime(&out, info.uptime);
    field(&out, "  ##   ##        ##    ", "Tasks  ");
    number(&out, info.procs);
    field(&out, "  ##    ##  ######     ", "Memory ");
    number(&out, (info.totalram - info.freeram) * info.mem_unit);
    add(&out, " / ");
    number(&out, info.totalram * info.mem_unit);
    add(&out, " cells");
    field(&out, "  zero has two sides   ", "Load   ");
    for (i = 0; i < 3; i++) {
        if (i) add(&out, "  ");
        load(&out, info.loads[i]);
    }
    add(&out, "\n");
    if (out.used < 0) return report(io, "kfetch: output too long\n");
    return tr_write_all(io, 1, out.text, out.used) != out.used;
}

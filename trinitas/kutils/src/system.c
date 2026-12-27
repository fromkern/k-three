/* SPDX-License-Identifier: EUPL-1.2 */
#include "ku_system.h"

void ku_add(struct ku_report *out, const char *value)
{
    long n = tr_strlen(value);
    if (out->used < 0 || n < 0 || n > (long)sizeof(out->text) - out->used) {
        out->used = -1;
        return;
    }
    tr_memcpy(out->text + out->used, value, n);
    out->used += n;
}

void ku_number(struct ku_report *out, long value)
{
    char text[16];
    if (tr_format_long(value, text, 16) < 0) out->used = -1;
    else ku_add(out, text);
}

void ku_duration(struct ku_report *out, long seconds)
{
    if (seconds >= 86400) {
        ku_number(out, seconds / 86400);
        ku_add(out, "d ");
    }
    if (seconds >= 3600) {
        ku_number(out, seconds / 3600 % 24);
        ku_add(out, "h ");
    }
    if (seconds >= 60) {
        ku_number(out, seconds / 60 % 60);
        ku_add(out, "m ");
    }
    ku_number(out, seconds % 60);
    ku_add(out, "s");
}

static void load(struct ku_report *out, unsigned long raw)
{
    /* Linux SI_LOAD_SHIFT defines a numeric scale, not a T27 shift. */
    long fraction = (raw % TR_LOAD_UNIT) * 100 / TR_LOAD_UNIT;
    ku_number(out, raw / TR_LOAD_UNIT);
    ku_add(out, fraction < 10 ? ".0" : ".");
    ku_number(out, fraction);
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

void ku_loads(struct ku_report *out, const struct tr_sysinfo *info, const char *separator)
{
    for (int i = 0; i < 3; i++) {
        if (i) ku_add(out, separator);
        load(out, info->loads[i]);
    }
}

int ku_utsname(struct tr_utsname *uts)
{
    return tr_uname(uts) || !valid_uts(uts->sysname) || !valid_uts(uts->nodename) ||
           !valid_uts(uts->release) || !valid_uts(uts->version) || !valid_uts(uts->machine);
}

/* Check all counts that the reports multiply by the returned cell unit. */
int ku_sysinfo(struct tr_sysinfo *info)
{
    unsigned long limit;
    if (tr_sysinfo(info) || info->uptime < 0 || !info->mem_unit) return 1;
    limit = TR_WORD_MAX / info->mem_unit;
    return info->freeram > info->totalram || info->totalram > limit ||
           info->freeswap > info->totalswap || info->totalswap > limit ||
           info->sharedram > limit || info->bufferram > limit;
}

static int diagnostic(const struct tr_io *io, int status, const char *message)
{
    tr_write_all(io, 2, message, tr_strlen(message));
    return status;
}

int ku_flush(const struct tr_io *io, const struct ku_report *out)
{
    if (out->used < 0) return diagnostic(io, 1, "system report too long\n");
    return tr_write_all(io, 1, out->text, out->used) != out->used;
}

static void uts_field(struct ku_report *out, const char *value)
{
    if (out->used) ku_add(out, " ");
    ku_add(out, value);
}

int ku_uname(const struct tr_io *io, int argc, char **argv)
{
    struct tr_utsname uts;
    struct ku_report out;
    int system = argc == 1, node = 0, release = 0, version = 0, machine = 0;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (*arg != '-' || !arg[1]) goto usage;
        for (int j = 1; arg[j]; j++) {
            if (arg[j] == 'a') system = node = release = version = machine = 1;
            else if (arg[j] == 's') system = 1;
            else if (arg[j] == 'n') node = 1;
            else if (arg[j] == 'r') release = 1;
            else if (arg[j] == 'v') version = 1;
            else if (arg[j] == 'm') machine = 1;
            else goto usage;
        }
    }
    if (ku_utsname(&uts)) return diagnostic(io, 1, "uname: cannot read uname\n");
    out.used = 0;
    if (system) uts_field(&out, uts.sysname);
    if (node) uts_field(&out, uts.nodename);
    if (release) uts_field(&out, uts.release);
    if (version) uts_field(&out, uts.version);
    if (machine) uts_field(&out, uts.machine);
    ku_add(&out, "\n");
    return ku_flush(io, &out);
usage:
    return diagnostic(io, 2, "usage: uname [-asnrvm]\n");
}

int ku_uptime(const struct tr_io *io, int argc, char **argv)
{
    struct tr_sysinfo info;
    struct ku_report out;
    if (argc != 1 && (argc != 2 || tr_strcmp(argv[1], "-p")))
        return diagnostic(io, 2, "usage: uptime [-p]\n");
    if (tr_sysinfo(&info) || info.uptime < 0)
        return diagnostic(io, 1, "uptime: cannot read sysinfo\n");
    out.used = 0;
    ku_add(&out, "up ");
    ku_duration(&out, info.uptime);
    if (argc == 1) {
        ku_add(&out, ", load average: ");
        ku_loads(&out, &info, ", ");
    }
    ku_add(&out, "\n");
    return ku_flush(io, &out);
}

/* Each column is at least 14 cells wide. A human-readable suffix describes
 * groups of 1024 T27 cells, never the host's allocation size. */
static void column(struct ku_report *out, unsigned long cells, long unit)
{
    long scale = unit;
    long start = out->used;
    long width;
    if (!unit) {
        scale = 1;
        while (cells / scale >= 1024 && scale < 1073741824L) scale *= 1024;
    }
    ku_number(out, cells / scale);
    if (!unit) {
        if (scale > 1) {
            ku_add(out, ".");
            ku_number(out, (cells % scale) * 10 / scale);
        }
        if (scale == 1) ku_add(out, "c");
        else if (scale == 1024) ku_add(out, "Kc");
        else if (scale == 1048576) ku_add(out, "Mc");
        else ku_add(out, "Gc");
    }
    if (out->used < 0) return;
    width = out->used - start;
    if (width < 14) {
        for (long i = width; i < 14; i++) ku_add(out, " ");
        if (out->used < 0) return;
        tr_memmove(out->text + out->used - width, out->text + start, width);
        tr_memset(out->text + start, ' ', 14 - width);
    }
}

int ku_free(const struct tr_io *io, int argc, char **argv)
{
    struct tr_sysinfo info;
    struct ku_report out;
    long unit = 1;
    if (argc == 2 && !tr_strcmp(argv[1], "-k")) unit = 1024;
    else if (argc == 2 && !tr_strcmp(argv[1], "-m")) unit = 1048576;
    else if (argc == 2 && !tr_strcmp(argv[1], "-h")) unit = 0;
    else if (argc != 1) return diagnostic(io, 2, "usage: free [-h | -k | -m]\n");
    if (ku_sysinfo(&info)) return diagnostic(io, 1, "free: cannot read sysinfo\n");
    out.used = 0;
    if (unit == 1024) ku_add(&out, "Kcells");
    else if (unit == 1048576) ku_add(&out, "Mcells");
    else ku_add(&out, "Cells ");
    ku_add(&out, "         total          used          free        shared       buffers\n");
    ku_add(&out, "Mem:  ");
    column(&out, info.totalram * info.mem_unit, unit);
    column(&out, (info.totalram - info.freeram) * info.mem_unit, unit);
    column(&out, info.freeram * info.mem_unit, unit);
    column(&out, info.sharedram * info.mem_unit, unit);
    column(&out, info.bufferram * info.mem_unit, unit);
    ku_add(&out, "\nSwap: ");
    column(&out, info.totalswap * info.mem_unit, unit);
    column(&out, (info.totalswap - info.freeswap) * info.mem_unit, unit);
    column(&out, info.freeswap * info.mem_unit, unit);
    ku_add(&out, "\n");
    return ku_flush(io, &out);
}

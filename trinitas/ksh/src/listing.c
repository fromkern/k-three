/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh_storage.h"
#include "ku_system.h"

/* Convert a statx octet field to decimal without narrowing it to long.
 * For signed timestamps, complement the external representation only. */
static void decimal64(char *text, const unsigned char *src, int sign)
{
    int digit[8];
    char reverse[20];
    int negative = sign && src[7] >= 128;
    int carry = negative;
    int used = 0;
    int nonzero;
    for (int i = 0; i < 8; i++) {
        int v = negative ? 255 - src[i] + carry : src[i];
        digit[i] = v % 256;
        carry = v / 256;
    }
    do {
        carry = 0;
        nonzero = 0;
        for (int i = 7; i >= 0; i--) {
            int v = carry * 256 + digit[i];
            digit[i] = v / 10;
            carry = v % 10;
            if (digit[i]) nonzero = 1;
        }
        reverse[used++] = '0' + carry;
    } while (nonzero);
    if (negative) *text++ = '-';
    while (used) *text++ = reverse[--used];
    *text = 0;
}

static void permissions(struct ku_report *out, long mode)
{
    const char *types = "?pc?d?b?-?l?s???";
    char text[12];
    long selector = 256;
    long special = 2048;
    text[0] = types[mode / 4096];
    for (int n = 1; n <= 7; n += 3) {
        text[n] = mode / selector % 2 ? 'r' : '-';
        text[n + 1] = mode / (selector / 2) % 2 ? 'w' : '-';
        text[n + 2] = mode / (selector / 4) % 2 ? 'x' : '-';
        if (mode / special % 2) {
            if (n == 7) text[n + 2] = text[n + 2] == 'x' ? 't' : 'T';
            else text[n + 2] = text[n + 2] == 'x' ? 's' : 'S';
        }
        selector /= 8;
        special /= 2;
    }
    text[10] = ' ';
    text[11] = 0;
    ku_add(out, text);
}

static void padded(struct ku_report *out, long n, long width)
{
    char text[16];
    long size = tr_format_long(n, text, 16);
    while (size++ < width) ku_add(out, "0");
    ku_add(out, text);
}

/* Gregorian calendar in March-based 400-year cycles. Preserve the
 * signed kernel seconds and nanoseconds for dates outside years 1..9999. */
static void modified(struct ku_report *out, const struct tr_stat *st)
{
    char text[22];
    long sec;
    decimal64(text, st->seconds, 1);
    if (tr_parse_long(text, &sec) || sec < -62135596800L || sec > 253402300799L) {
        ku_add(out, text);
        ku_add(out, "s+");
        ku_number(out, st->nsec);
        ku_add(out, "ns");
        return;
    }
    long days = (sec + 62135596800L) / 86400 + 306;
    long within = (sec + 62135596800L) % 86400;
    long day = days % 146097;
    long year = (day - day / 1460 + day / 36524 - day / 146096) / 365;
    day -= year * 365 + year / 4 - year / 100;
    long month = (5 * day + 2) / 153;
    day = day - (153 * month + 2) / 5 + 1;
    year += days / 146097 * 400 + (month >= 10);
    padded(out, year, 4);
    ku_add(out, "-");
    padded(out, month < 10 ? month + 3 : month - 9, 2);
    ku_add(out, "-");
    padded(out, day, 2);
    ku_add(out, " ");
    padded(out, within / 3600, 2);
    ku_add(out, ":");
    padded(out, within / 60 % 60, 2);
    ku_add(out, ":");
    padded(out, within % 60, 2);
    ku_add(out, ".");
    padded(out, st->nsec, 9);
}

static void safe_name(struct ku_report *out, const char *name)
{
    long start = out->used;
    ku_add(out, name);
    for (long i = start; i < out->used; i++)
        if (out->text[i] < 32 || out->text[i] == 127) out->text[i] = '?';
}

int ksh_long_entry(const struct tr_stat *st, const char *dir, const char *name, int slash)
{
    struct ku_report out;
    char text[22];
    out.used = 0;
    permissions(&out, st->mode);
    ku_number(&out, st->links);
    ku_add(&out, " ");
    ku_number(&out, st->uid);
    ku_add(&out, " ");
    ku_number(&out, st->gid);
    ku_add(&out, " ");
    decimal64(text, st->size, 0);
    for (long i = tr_strlen(text); i < 6; i++) ku_add(&out, " ");
    ku_add(&out, text);
    ku_add(&out, " ");
    modified(&out, st);
    ku_add(&out, " ");
    safe_name(&out, name);
    if (slash && st->mode / 4096 == TR_DT_DIR) ku_add(&out, "/");
    if (st->mode / 4096 == TR_DT_LNK) {
        char path[KSH_WORD + 729 + 1];
        long start = 0;
        if (dir) {
            start = tr_strlen(dir);
            tr_memcpy(path, dir, start);
            path[start++] = '/';
        }
        if (tr_strcpy_checked(path + start, sizeof(path) - start, name)) return 1;
        long len = tr_readlink(path, shell_path, K3_PATH_MAX);
        if (len < 0 || len >= K3_PATH_MAX) return ksh_path_error("ls", path, len);
        shell_path[len] = 0;
        ku_add(&out, " -> ");
        safe_name(&out, shell_path);
    }
    ku_add(&out, "\n");
    return ku_flush(&terminal.raw, &out);
}

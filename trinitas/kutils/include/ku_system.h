/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KU_SYSTEM_H
#define TRINITAS_KU_SYSTEM_H
#include "trklibc.h"
#include "trlinux.h"

struct ku_report {
    char text[2187];
    long used;
};

void ku_add(struct ku_report *out, const char *value);
void ku_number(struct ku_report *out, long value);
void ku_duration(struct ku_report *out, long seconds);
void ku_loads(struct ku_report *out, const struct tr_sysinfo *info, const char *separator);
int ku_sysinfo(struct tr_sysinfo *info);
int ku_utsname(struct tr_utsname *uts);
int ku_flush(const struct tr_io *io, const struct ku_report *out);
int ku_uname(const struct tr_io *io, int argc, char **argv);
int ku_uptime(const struct tr_io *io, int argc, char **argv);
int ku_free(const struct tr_io *io, int argc, char **argv);
#endif

/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KFETCH_H
#define TRINITAS_KFETCH_H
#include "trklibc.h"

int kfetch_run(const struct tr_io *io, int argc, char **argv,
               const char *term, int plain);
#endif

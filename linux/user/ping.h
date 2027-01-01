/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_PING_H
#define K3_PING_H
#include "trklibc.h"
int knet_ping(const struct tr_io *io, int argc, char **argv);
long knet_parse_address(const char *p);
int knet_dns(const struct tr_io *io, int argc, char **argv);
int knet_lookup(const struct tr_io *io, long fd, const char *host, long server,
                long *address);
int knet_wget(const struct tr_io *io, int argc, char **argv);
#endif

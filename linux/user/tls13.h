/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_TLS13_H
#define TRINITAS_TLS13_H
#include "trklibc.h"
#include <asm/k3_crypto.h>

/* One connection per process. Keep record and transcript storage in
 * private zero-filled T27X pages, not on the small process stack. */
#define TLS_LIMIT 16640
#define TLS_TRANSCRIPT 19683
struct tls_keys {
    char key[16], iv[12];
    long sequence;
};
struct tls_client {
    long fd;
    const struct tr_io *io;
    struct tls_keys tx, rx;
    int used, processed, pos, end, closed, ccs;
    char pub[1024];
    int pub_len;
};
#ifdef K3_TLS_STORAGE
struct tls_client tls;
char tls_transcript[TLS_TRANSCRIPT];
char tls_record[5 + TLS_LIMIT];
char tls_work[K3C_MAX];
#else
extern struct tls_client tls;
extern char tls_transcript[];
extern char tls_record[];
extern char tls_work[];
#endif
int tls_start(const struct tr_io *io, long fd, const char *host);
int tls_write(const char *data, int n);
int tls_read(char *data, int n);
void tls_stop(void);
#endif

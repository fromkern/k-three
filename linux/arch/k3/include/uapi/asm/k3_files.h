/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef _UAPI_ASM_K3_FILES_H
#define _UAPI_ASM_K3_FILES_H

#define __NR_unlink      10
#define __NR_rename      38
#define __NR_mkdir       39
#define __NR_rmdir       40
#define __NR_readlink    85
#define __NR_ftruncate   93
#define __NR_statx      196
#define __NR_utimensat  197

#ifndef __ASSEMBLY__
/* r1 and r2 carry dfd and path. r4 points at the remaining native cells.
 * Nested addresses are user pointers and occupy one T27 cell each. */
struct k3_statx_tail {
    unsigned int flags;
    unsigned int mask;
    void *result;
};

struct k3_utimensat_tail {
    void *times;
    int flags;
};
#endif
#endif

/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef _UAPI_ASM_K3_DIRECTORY_H
#define _UAPI_ASM_K3_DIRECTORY_H

/* K3 Linux directory calls, in the same selector space as asm/unistd.h. */
#define __NR_chdir      12
#define __NR_getcwd    194
#define __NR_getdents  195

/* getdents uses native unsigned long, unsigned long, unsigned short
 * followed by a NUL-terminated name and the final type cell. */
#define K3_DIRENT_RECLEN 2
#define K3_DIRENT_NAME   3
#define K3_DT_DIR        4
#define K3_PATH_MAX      4096

#endif

/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _K3_RWONCE_H
#define _K3_RWONCE_H
/* One native word is one LOAD/STORE. These interfaces do not provide a memory
 * barrier or atomic multiword aggregate access. Reject aggregates and wider
 * objects instead of silently using multiple loads/stores for READ_ONCE. */
#define __k3_once_size(x) ((void)sizeof(char[(sizeof(x) == 1) ? 1 : -1]))
#define __READ_ONCE(x) (*(const volatile __typeof__(x) *)&(x))
#define __WRITE_ONCE(x, value) (*(volatile __typeof__(x) *)&(x) = (value))
#define READ_ONCE(x) ({ __k3_once_size(x); __READ_ONCE(x); })
#define WRITE_ONCE(x, value) ({ __k3_once_size(x); __WRITE_ONCE(x, value); })
#define READ_ONCE_NOCHECK(x) READ_ONCE(x)
#define read_word_at_a_time(address) READ_ONCE(*(const unsigned long *)(address))
#endif

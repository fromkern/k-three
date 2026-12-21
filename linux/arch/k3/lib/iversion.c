// SPDX-License-Identifier: GPL-2.0-only
/* Build the two VFS change-counter operations independently of libfs. */
#ifdef CONFIG_MODULES
#error Native inode version counters require built-in linkage
#endif
#define __DISABLE_EXPORTS
#define K3_IVERSION_UNIT
#include "../../../fs/libfs.c"

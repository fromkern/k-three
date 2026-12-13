/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_FILE_OFFSETS_H
#define K3_FILE_OFFSETS_H

#include <linux/types.h>
#include <asm/page.h>
#include <asm/k3_math54.h>
#include <asm/k3_wire.h>
#include <vdso/limits.h>

/* Full signed loff_t is wider than the page cache. Its maximum is the
 * end-of-file sentinel for inclusive ranges, not an allocatable size.
 * The cache limit reserves the final pgoff_t, like the narrow-index VFS.
 * (3^27 - 1) * PAGE_SIZE has balanced limbs -PAGE_SIZE and PAGE_SIZE. */
#define K3_OFFSET_MAX ((loff_t){ LONG_MAX, LONG_MAX })
#define K3_PAGE_CACHE_LIMIT ((loff_t){ -(long)PAGE_SIZE, (long)PAGE_SIZE })

/* The write already advanced ki_pos. Keep both results unchanged if an
 * endpoint lies outside the signed 54-trit domain. */
static inline bool k3_write_interval(loff_t pos, ssize_t count, loff_t *start, loff_t *end)
{
    loff_t amount = { count, 0 };
    loff_t one = { 1, 0 };
    loff_t first, last;

    if (!k3_s54_combine(&pos, &amount, true, 0, &first) ||
        !k3_s54_combine(&pos, &one, true, 0, &last))
        return false;
    *start = first;
    *end = last;
    return true;
}

/* Linux accounts st_blocks in units of 512 independently of filesystem
 * block and native page geometry. Preserve i_bytes as the remainder. */
static inline loff_t k3_inode_bytes(blkcnt_t blocks, unsigned int remainder)
{
    __k3_u54 unit = { 512, 0 }, tail = { remainder, 0 }, total;
    loff_t result;

    if (remainder >= 512 || !k3_u54_muladd_shr(&blocks, &unit, &tail, 0, &total))
        __builtin_trap();
    k3_s54_from_magnitude(&total, 0, &result);
    return result;
}

/* filldir_t takes a Linux dirent field by value. A full native inode
 * number can span the low and high halves of that external field. */
static inline u64 k3_dirent_ino(ino_t ino)
{
    u64 result = { 0 };

    if (!k3_wire_put(result.octets, 8, 0, 32, ino % 4294967296UL) ||
        !k3_wire_put(result.octets, 8, 32, 32, ino / 4294967296UL))
        __builtin_trap();
    return result;
}

/* Linux directory types occupy the low four bits of d_type. Pass the
 * actor only the additional flags it accepts, including future flags. */
static inline unsigned int k3_dirent_type(unsigned int type, unsigned int allowed)
{
    unsigned int result = type % 16;
    unsigned int place = 16;

    type /= 16;
    allowed /= 16;
    while (type && allowed) {
        if (type % 2 && allowed % 2)
            result += place;
        type /= 2;
        allowed /= 2;
        place *= 2;
    }
    return result;
}
#endif

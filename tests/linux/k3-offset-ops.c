/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/fs.h>

static bool k3_emit_check(struct dir_context *ctx, const char *name, int len,
                          loff_t pos, u64 ino, unsigned int type)
{
    unsigned long lo, hi;

    if (!k3_wire_get(ino.octets, 8, 0, 32, &lo) ||
        !k3_wire_get(ino.octets, 8, 32, 32, &hi)) return false;
    if (lo != 2030534586UL || hi != 1775) return false;
    if (len != 1 || name[0] != 'x' || type != DT_REG + FILLDIR_FLAG_NOINTR)
        return false;
    ctx->count += 1;
    ctx->pos.low = 0;
    return pos.low == -123 && pos.high == 47;
}

int k3_offset_ops(void);
int k3_offset_ops(void)
{
    loff_t pos = { LONG_MIN, 1 }, start, end;
    loff_t limit = MAX_LFS_FILESIZE;
    loff_t sentinel = OFFSET_MAX;
    struct inode inode;
    struct dir_context ctx;
    u64 field;
    _Static_assert(sizeof(loff_t) == 2 && sizeof(off_t) == 1);
    if (limit.low != -729 || limit.high != 729) return 1;
    if (sentinel.low != LONG_MAX || sentinel.high != LONG_MAX) return 2;
    if (MAX_NON_LFS != 2147483647UL || OFFT_OFFSET_MAX != LONG_MAX) return 3;

    if (!k3_write_interval(pos, 2, &start, &end)) return 4;
    if (start.low != LONG_MAX - 1 || start.high || end.low != LONG_MAX || end.high) return 5;
    pos = (loff_t){ LONG_MIN, LONG_MIN };
    if (k3_write_interval(pos, 0, &start, &end) || start.low != LONG_MAX - 1 ||
        end.low != LONG_MAX) return 6;
    if (k3_write_interval(sentinel, -1, &start, &end)) return 7;
    pos = (loff_t){ 0 };
    if (!k3_write_interval(pos, 0, &start, &end) || start.low ||
        start.high || end.low != -1 || end.high) return 8;
    inode.i_blocks = (blkcnt_t){ ULONG_MAX, 0 };
    inode.i_bytes = 511;
    pos = __inode_get_bytes(&inode);
    if (pos.low != -1 || pos.high != 512) return 9;
    i_size_write(&inode, pos);
    if (k3_s54_compare(&pos, &inode.i_size)) return 10;
    if (!is_zero_ino(4294967296UL) || is_zero_ino(4294967297UL)) return 11;
    if (S_DT(S_IFREG + 0644) != DT_REG || DT_MAX != 16) return 12;

    field = k3_dirent_ino(ULONG_MAX);
    ctx.actor = k3_emit_check;
    ctx.pos = (loff_t){ -123, 47 };
    ctx.dt_flags_mask = FILLDIR_FLAG_NOINTR;
    ctx.count = 0;
    if (!dir_emit(&ctx, "x", 1, field, DT_REG + FILLDIR_FLAG_NOINTR + 256)) return 13;
    if (ctx.count != 1 || ctx.pos.low) return 14;
    if (!extensible_ioctl_valid(3221749761UL, 3221291009UL, 8)) return 15;
    if (extensible_ioctl_valid(3221749761UL, 3221291009UL, 9)) return 16;
    return extensible_ioctl_valid(3221749761UL, 1073807361UL, 1);
}

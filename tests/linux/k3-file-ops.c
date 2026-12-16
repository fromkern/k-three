/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/file_ref.h>
#include <linux/file.h>
#include <linux/fdtable.h>
#include <uapi/linux/close_range.h>
#include <linux/time64.h>
#include <linux/quota.h>
#include <asm/fcntl.h>
#include <linux/unicode.h>
#include <asm/k3_fmode.h>

int k3_file_ops(void);
int k3_file_ops(void)
{
    fmode_t mode = k3_open_fmode(2);
    fmode_t high = k3_fmode_bit(29);
    fmode_t both = k3_fmode_join(k3_fmode_bit(25), k3_fmode_bit(26));
    fmode_t zero = { };
    file_ref_t refs;
    unsigned long saved = arch_local_irq_save();
    k3_fmode_replace(&mode, zero, k3_fmode_join(high, both));
    if (mode.bits.words[1] != 9 || k3_notify_mode(&mode) != 4) return 1;
    k3_fmode_replace(&mode, both, k3_fmode_bit(25));
    if (k3_notify_mode(&mode) != 1 || !k3_fmode_has(&mode, high)) return 2;
    if (!arch_irqs_disabled()) return 3;
    arch_local_irq_restore(saved);
    k3_fmode_replace(&mode, both, zero);
    if (mode.bits.words[0] != 4 || mode.bits.words[1] != 9) return 4;
    if (k3_open_fmode(1024).bits.words[0] != 1 ||
        k3_open_fmode(1025).bits.words[0] != 3 ||
        k3_open_fmode(1027).bits.words[0] != 0) return 5;
    if (k3_decode_rwf(-1) != -1 || k3_decode_rwf(512) != -1 ||
        k3_decode_rwf(511) != 9841 || k3_decode_rwf(0) != 0) return 6;
    for (int i = 0, raw = 1; i < 9; ++i, raw *= 2)
        if (k3_decode_rwf(raw) != (1 << i)) return 7;
    file_ref_init(&refs, 1);
    if (file_ref_read(&refs) != 1 || !file_ref_get(&refs) || file_ref_read(&refs) != 2) return 8;
    atomic_long_set(&refs.refcnt, FILE_REF_MAXREF);
    if (file_ref_get(&refs) || __file_ref_read_raw(&refs) != FILE_REF_MAXREF + 1UL) return 9;
    atomic_long_set(&refs.refcnt, FILE_REF_DEAD);
    if (file_ref_get(&refs) || file_ref_read(&refs) != 0) return 10;
    atomic_long_set(&refs.refcnt, -1);
    if (__file_ref_read_raw(&refs) != FILE_REF_NOREF) return 11;
    if (UTF8_LATEST != 786688 || unicode_major(UTF8_LATEST) != 12 ||
        unicode_minor(UTF8_LATEST) != 1 || unicode_rev(UTF8_LATEST)) return 12;
    if (unicode_rev(UNICODE_AGE(1, 3, 255)) != 255) return 13;
    atomic_t count;
    atomic_set(&count, 0);
    if (!atomic_inc_unless_negative(&count) || atomic_dec_unless_positive(&count)) return 14;
    if (atomic_read(&count) != 1) return 15;
    atomic_set(&count, 0);
    if (!atomic_dec_unless_positive(&count) || atomic_inc_unless_negative(&count)) return 16;
    if (atomic_read(&count) != -1) return 17;
    atomic_set(&count, 3812798742493L);
    if (!atomic_inc_unless_negative(&count) || atomic_read(&count) != -3812798742493L) return 18;
    if (!atomic_dec_unless_positive(&count) || atomic_read(&count) != 3812798742493L) return 19;
    struct file *top = (struct file *)7625597484986UL;
    struct fd borrowed = BORROWED_FD(top);
    struct fd cloned = CLONED_FD(top);
    cloned.word |= FDPUT_POS_UNLOCK;
    if (fd_empty(borrowed) || !fd_empty(EMPTY_FD) || borrowed.word) return 20;
    if (fd_file(cloned) != top || cloned.word != 4 || fd_file(borrowed) != top) return 21;
    if (sizeof(qsize_t) != 2 || dquot_state_types(DQUOT_SUSPENDED | (DQUOT_SUSPENDED << 2),
                                                DQUOT_SUSPENDED) != 10) return 22;
    if (O_SYNC != 04010000 || O_TMPFILE != 020200000) return 23;
    _Static_assert(NR_OPEN_DEFAULT == 27);
    _Static_assert(CLOSE_RANGE_UNSHARE == 2 && CLOSE_RANGE_CLOEXEC == 4);
    struct files_struct files = { 0 };
    files.fdt = &files.fdtab;
    files.fdtab.fd = files.fd_array;
    files.fdtab.max_fds = NR_OPEN_DEFAULT;
    files.fd_array[26] = top;
    if (files_lookup_fd_raw(&files, 26) != top || files_lookup_fd_raw(&files, 27))
        return 24;
    unsigned long slots[2] = { 0 };
    bitmap_set(slots, 0, 28);
    if (slots[0] != LONG_MAX || slots[1] != 1 || find_next_zero_bit(slots, 54, 26) != 28)
        return 25;
    return 0;
}

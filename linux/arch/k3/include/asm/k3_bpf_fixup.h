/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef K3_BPF_FIXUP_H
#define K3_BPF_FIXUP_H

#include <linux/errno.h>
#include <asm/k3_bpf.h>

/* BPF displacements count instructions. Compute the delta in a native
 * signed word, then check the encoded field before touching the program.
 * The probe walks the old image with positions from the new image. */
static inline int k3_bpf_adjust_jump(struct bpf_insn *insn, int pos, int end_old,
                                     int end_new, int curr, bool probe)
{
    struct k3_bpf_fields f;
    int displacement, delta = end_new - end_old;
    unsigned int op, cls;
    bool wide;

    if (!k3_bpf_decode(insn, &f))
        return -EINVAL;
    cls = BPF_CLASS(f.code);
    op = BPF_OP(f.code);
    if (f.code == BPF_LD + BPF_IMM + BPF_DW && f.src == BPF_PSEUDO_FUNC) {
        wide = true;
    } else {
        if ((cls != BPF_JMP && cls != BPF_JMP32) || op == BPF_EXIT)
            return 0;
        if (op == BPF_CALL && f.src != BPF_PSEUDO_CALL)
            return 0;
        wide = op == BPF_CALL || f.code == BPF_JMP32 + BPF_JA;
    }
    displacement = wide ? f.immediate : f.offset;
    if (curr < pos && curr + displacement + 1 >= end_old)
        displacement += delta;
    else if (curr >= end_new && curr + displacement + 1 < end_new)
        displacement -= delta;
    else
        return 0;

    if (wide)
        f.immediate = displacement;
    else
        f.offset = displacement;
    /* The encoder is transactional and validates both signed ranges. */
    struct bpf_insn encoded;
    if (!k3_bpf_encode(&encoded, &f))
        return -ERANGE;
    if (!probe)
        *insn = encoded;
    return 0;
}

/* Map references have process-local descriptors. Hash the same canonical
 * eight-octet records as Linux, leaving the executable instructions intact. */
static inline int k3_bpf_tag_copy(struct bpf_insn *dst, const struct bpf_insn *src,
                                  unsigned int count)
{
    bool map = false;
    unsigned int i;

    for (i = 0; i < count; i++) {
        struct k3_bpf_fields f;
        if (!k3_bpf_decode(&src[i], &f))
            return -EINVAL;
        if (!map && f.code == BPF_LD + BPF_IMM + BPF_DW &&
            (f.src == BPF_PSEUDO_MAP_FD || f.src == BPF_PSEUDO_MAP_VALUE)) {
            map = true;
            f.immediate = 0;
        } else {
            if (map && !f.code && !f.dst && !f.src && !f.offset)
                f.immediate = 0;
            map = false;
        }
        if (!k3_bpf_encode(&dst[i], &f))
            return -EINVAL;
    }
    return 0;
}
#endif

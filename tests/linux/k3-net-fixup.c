/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/filter.h>
#include <asm/k3_bpf_fixup.h>

int k3_net_fixup(void);
int k3_net_fixup(void)
{
    struct k3_bpf_fields f = { BPF_JMP + BPF_JEQ, 1, 0, 7, -7 };
    struct bpf_insn src[3], dst[3];

    if (!k3_bpf_encode(src, &f) || k3_bpf_adjust_jump(src, 3, 4, 7, 0, true) ||
        !k3_bpf_decode(src, &f) || f.offset != 7) return 1;
    if (k3_bpf_adjust_jump(src, 3, 4, 7, 0, false) ||
        !k3_bpf_decode(src, &f) || f.offset != 10 || f.immediate != -7) return 2;
    f.offset = -6;
    if (!k3_bpf_encode(src, &f) || k3_bpf_adjust_jump(src, 3, 4, 7, 8, false) ||
        !k3_bpf_decode(src, &f) || f.offset != -9) return 3;
    f.offset = 32767;
    if (!k3_bpf_encode(src, &f) || k3_bpf_adjust_jump(src, 3, 4, 7, 0, true) != -ERANGE ||
        k3_bpf_adjust_jump(src, 3, 4, 7, 0, false) != -ERANGE ||
        !k3_bpf_decode(src, &f) || f.offset != 32767) return 4;
    f.code = BPF_JMP32 + BPF_JA;
    f.offset = 0;
    f.immediate = -2147483648L;
    if (!k3_bpf_encode(src, &f) || k3_bpf_adjust_jump(src, 3, 4, 7, 8, false) != -ERANGE ||
        !k3_bpf_decode(src, &f) || f.immediate != -2147483648L) return 5;
    f.code = BPF_JMP + BPF_CALL;
    f.immediate = 14;
    f.src = 0;
    if (!k3_bpf_encode(src, &f) || k3_bpf_adjust_jump(src, 3, 7, 3, 0, false) ||
        !k3_bpf_decode(src, &f) || f.immediate != 14) return 6;
    f.src = BPF_PSEUDO_CALL;
    if (!k3_bpf_encode(src, &f) || k3_bpf_adjust_jump(src, 3, 7, 3, 0, false) ||
        !k3_bpf_decode(src, &f) || f.immediate != 10) return 7;
    f.code = BPF_LD + BPF_IMM + BPF_DW;
    f.src = BPF_PSEUDO_FUNC;
    if (!k3_bpf_encode(src, &f) || k3_bpf_adjust_jump(src, 3, 4, 7, 0, false) ||
        !k3_bpf_decode(src, &f) || f.immediate != 13) return 8;
    f.src = BPF_PSEUDO_MAP_VALUE;
    if (!k3_bpf_encode(src, &f)) return 9;
    f.code = f.dst = f.src = 0;
    f.immediate = -215;
    if (!k3_bpf_encode(src + 1, &f) || !k3_bpf_encode(src + 2, &f) ||
        k3_bpf_tag_copy(dst, src, 3)) return 10;
    if (!k3_bpf_decode(dst, &f) || f.immediate || f.src != BPF_PSEUDO_MAP_VALUE ||
        !k3_bpf_decode(dst + 1, &f) || f.immediate ||
        !k3_bpf_decode(dst + 2, &f) || f.immediate != -215 ||
        !k3_bpf_decode(src, &f) || f.immediate != 13) return 11;
    src->code.octets[0] = 256;
    if (k3_bpf_tag_copy(dst, src, 3) != -EINVAL ||
        k3_bpf_adjust_jump(src, 0, 0, 1, 2, false) != -EINVAL) return 12;
    return 0;
}

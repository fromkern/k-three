/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/bpf.h>

static struct bpf_map map;

int k3_net_program(void);
int k3_net_program(void)
{
    struct bpf_insn insn = { 0 };

    if (offsetof(struct bpf_prog, insns) != sizeof(struct bpf_prog) ||
        offsetof(struct bpf_prog, insnsi) != sizeof(struct bpf_prog) ||
        sizeof(struct bpf_insn) != 8 || sizeof(struct sock_filter) != 8)
        return 171;
    insn.code.octets[0] = 24;
    insn.regs.octets[0] = BPF_PSEUDO_FUNC * 16 + 7;
    if (!bpf_is_ldimm64(&insn) || !bpf_pseudo_func(&insn))
        return 172;
    insn.regs.octets[0] = BPF_PSEUDO_FUNC;
    if (bpf_pseudo_func(&insn))
        return 173;
    if (!DYNPTR_TYPE_SKB_META || !type_is_alloc(MEM_ALLOC) ||
        type_is_alloc(DYNPTR_TYPE_SKB_META))
        return 174;
    map.map_flags = 129;
    if (!bpf_map_flags_access_ok(map.map_flags) ||
        bpf_map_flags_to_cap(&map) != BPF_MAP_CAN_READ)
        return 175;
    map.map_flags = 257;
    if (bpf_map_flags_to_cap(&map) != BPF_MAP_CAN_WRITE ||
        bpf_map_flags_access_ok(384))
        return 176;
    map.map_flags = 64;
    if (bpf_map_flags_to_cap(&map) != (BPF_MAP_CAN_READ | BPF_MAP_CAN_WRITE))
        return 177;
    return 0;
}

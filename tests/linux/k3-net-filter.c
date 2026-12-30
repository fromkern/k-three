/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/bpf_verifier.h>

/* K3's static aggregate initializer limit is smaller than the verifier.
 * Reserve its exact size as zero-initialized, word-aligned guest BSS. */
static unsigned long storage[sizeof(struct bpf_verifier_env)];
#define env (*(struct bpf_verifier_env *)storage)
int k3_net_filter(void);
int k3_net_filter(void)
{
    struct bpf_insn insn;
    struct k3_bpf_fields fields = { 0xbf, 3, 4, -1, 0 };
    struct tnum tn = { 0 };
    u64 flags = { { 11 } }, allowed = { { 8 } };
    int i;

    if (!k3_bpf_encode(&insn, &fields) || !insn_is_mov_percpu_addr(&insn))
        return 231;
    fields.code = 0xc3;
    fields.immediate = BPF_LOAD_ACQ;
    if (!k3_bpf_encode(&insn, &fields) || !bpf_atomic_is_load_acq(&insn))
        return 232;
    if (!k3_xdp_redirect_flags(flags, allowed))
        return 233;
    flags.octets[7] = 128;
    if (k3_xdp_redirect_flags(flags, allowed))
        return 234;
    if (!tnum_is_const(tn) || tnum_is_unknown(tn))
        return 235;
    tn.mask.octets[4] = 1;
    if (!tnum_subreg_is_const(tn) || tnum_is_const(tn))
        return 236;
    for (i = 0; i < 8; i++)
        tn.mask.octets[i] = 255;
    if (!tnum_is_unknown(tn))
        return 237;
    mark_verifier_state_clean(&env);
    mark_reg_scratched(&env, 31);
    mark_stack_slot_scratched(&env, 27);
    mark_stack_slot_scratched(&env, 63);
    if (!reg_scratched(&env, 31) || !stack_slot_scratched(&env, 27) ||
        !stack_slot_scratched(&env, 63) || stack_slot_scratched(&env, 26))
        return 238;
    mark_verifier_state_clean(&env);
    if (verifier_state_scratched(&env))
        return 239;
    mark_verifier_state_scratched(&env);
    for (i = 0; i < 64; i++)
        if (!stack_slot_scratched(&env, i))
            return 240;
    if (bpf_prog_size(3) != sizeof(struct bpf_prog) + 24 ||
        !bpf_ctx_narrow_access_ok(0, 4, 8) || bpf_ctx_narrow_access_ok(0, 3, 8) ||
        bpf_ctx_narrow_access_offset(11, 1, 8) != 3)
        return 241;
    return 0;
}

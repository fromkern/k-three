/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/btf.h>
#include <crypto/sha2.h>
#include <asm/k3_bpf.h>

_Static_assert(sizeof(struct bpf_insn) == 8, "extended instruction width");
_Static_assert(sizeof(struct sock_filter) == 8, "classic instruction width");
_Static_assert(__builtin_offsetof(struct bpf_insn, imm) == 4, "immediate offset");
_Static_assert(__builtin_offsetof(struct bpf_raw_tracepoint_args, args) == 0, "argument base");
_Static_assert(sizeof(struct btf_type) == 12, "BTF type width");

static struct sock_filter classic[] = {
    BPF_STMT(BPF_LD + BPF_H + BPF_ABS, 12),
    BPF_JUMP(BPF_JMP + BPF_JEQ + BPF_K, 0x0800, 0, 1),
    BPF_STMT(BPF_RET + BPF_K, 0xffffffffUL),
    BPF_STMT(BPF_RET + BPF_K, 0)
};
static u64 address = { { 186, 127, 7, 121, 239, 6, 0, 0 } };

int k3_net_bpf(void);
int k3_net_bpf(void)
{
    struct k3_bpf_fields input = { 0xbf, 7, 10, -32768, -2147483648L };
    struct bpf_insn insn;
    struct k3_bpf_fields decoded;
    struct sock_filter filter;
    bpfptr_t ptr;
    u64 mask = BPF_F_CTXLEN_MASK;
    u64 encap = BPF_F_ADJ_ROOM_ENCAP_L2(0x123);
    int i;

    if (!k3_bpf_encode(&insn, &input) || insn.regs.octets[0] != 167 ||
        insn.off.octets[1] != 128 || insn.imm.octets[3] != 128) return 131;
    if (!k3_bpf_decode(&insn, &decoded) || decoded.dst != 7 || decoded.src != 10 ||
        decoded.offset != -32768 || decoded.immediate != -2147483648L ||
        BPF_CLASS(decoded.code) != BPF_ALU64 || BPF_OP(decoded.code) != BPF_MOV ||
        BPF_SRC(decoded.code) != BPF_X) return 132;
    input.offset = 32767;
    input.immediate = 2147483647;
    if (!k3_bpf_encode(&insn, &input) || !k3_bpf_decode(&insn, &decoded) ||
        decoded.offset != 32767 || decoded.immediate != 2147483647) return 133;
    input.offset++;
    if (k3_bpf_encode(&insn, &input) || insn.off.octets[1] != 127) return 134;
    insn.regs.octets[0] = 256;
    if (k3_bpf_decode(&insn, &decoded) || decoded.src != 10) return 135;
    if (mask.octets[4] != 255 || mask.octets[6] != 15 ||
        mask.octets[7] || encap.octets[7] != 35 || BPF_F_REDIRECT_FLAGS != 25) return 136;
    if (!k3_bpf_encode_filter(&filter, 0x15, 0, 1, 2048)) return 137;
    for (i = 0; i < 8; i++)
        if (((unsigned char *)&filter)[i] != ((unsigned char *)&classic[1])[i]) return 138;
    if (classic[0].code.octets[0] != 40 || classic[2].k.octets[3] != 255 ||
        k3_bpf_encode_filter(&filter, 65536, 0, 0, 0)) return 139;
    if (k3_make_bpfptr(address, false, &ptr) || bpfptr_is_kernel(ptr) ||
        (unsigned long)ptr.user != ULONG_MAX) return 140;
    address.octets[0]++;
    if (k3_make_bpfptr(address, true, &ptr) != -EFAULT || bpfptr_is_kernel(ptr) ||
        (unsigned long)ptr.user != ULONG_MAX) return 141;
    address.octets[0] = 256;
    if (k3_make_bpfptr(address, false, &ptr) != -EFAULT) return 142;
    address.octets[0] = 185;
    if (k3_make_bpfptr(address, true, &ptr) || !bpfptr_is_kernel(ptr) ||
        (unsigned long)ptr.kernel != ULONG_MAX - 1) return 143;
    return 0;
}

int k3_net_btf(void);
int k3_net_btf(void)
{
    struct btf_type type = { 0 };
    struct btf_member member = { 0 };
    struct btf_enum64 e = { 0 };
    struct crypto_sha256_state ctx;
    u64 result;

    type.info.octets[3] = 128 + BTF_KIND_STRUCT;
    type.info.octets[1] = 2;
    type.info.octets[0] = 9;
    member.offset.octets[3] = 7;
    member.offset.octets[2] = 1;
    member.offset.octets[0] = 5;
    if (!btf_is_composite(&type) || !btf_type_kflag(&type) || btf_vlen(&type) != 521 ||
        __btf_member_bit_offset(&type, &member) != 65541 ||
        __btf_member_bitfield_size(&type, &member) != 7) return 144;
    type.info.octets[3] = BTF_KIND_STRUCT;
    if (__btf_member_bit_offset(&type, &member) != 117506053 ||
        __btf_member_bitfield_size(&type, &member)) return 145;
    e.val_hi32.octets[3] = 255;
    e.val_lo32.octets[1] = 99;
    result = btf_enum64_value(&e);
    if (result.octets[7] != 255 || result.octets[1] != 99) return 146;
    sha224_block_init(&ctx);
    if (k3_btf_word(ctx.state[0]) != SHA224_H0 || k3_btf_word(ctx.state[7]) != SHA224_H7)
        return 147;
    sha256_block_init(&ctx);
    if (k3_btf_word(ctx.state[0]) != SHA256_H0 || k3_btf_word(ctx.state[7]) != SHA256_H7)
        return 148;
    return 0;
}

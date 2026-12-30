/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_BPF_INSN_H
#define K3_BPF_INSN_H

#include <uapi/linux/bpf.h>
#include <uapi/linux/filter.h>

/* BPF programs are external octet streams. Decode from stable storage
 * before interpreting. Register validity depends on the opcode and the
 * verifier, while this codec checks only the encoded field widths. */
struct k3_bpf_fields {
    unsigned int code, dst, src;
    int offset, immediate;
};

static inline int k3_bpf_decode(const struct bpf_insn *insn,
                                struct k3_bpf_fields *out)
{
    struct k3_bpf_fields result;
    const unsigned char *p = (const unsigned char *)insn;
    int i;

    for (i = 0; i < 8; i++)
        if (p[i] > 255)
            return 0;
    result.code = p[0];
    result.dst = p[1] % 16;
    result.src = p[1] / 16;
    result.offset = p[2] + 256 * (int)p[3];
    if (result.offset >= 32768)
        result.offset -= 65536;
    result.immediate = 0;
    for (i = 7; i >= 4; i--)
        result.immediate = result.immediate * 256 + (int)p[i];
    if (result.immediate >= 2147483648L)
        result.immediate -= 4294967296L;
    *out = result;
    return 1;
}

static inline int k3_bpf_encode(struct bpf_insn *out, const struct k3_bpf_fields *in)
{
    struct bpf_insn result;
    int offset = in->offset;
    int imm = in->immediate;
    int i;

    if (in->code > 255 || in->dst > 15 || in->src > 15 ||
        offset < -32768 || offset > 32767 ||
        imm < -2147483648L || imm > 2147483647L)
        return 0;
    result.code.octets[0] = in->code;
    result.regs.octets[0] = 16 * in->src + in->dst;
    if (offset < 0)
        offset += 65536;
    result.off.octets[0] = offset % 256;
    result.off.octets[1] = offset / 256;
    if (imm < 0)
        imm += 4294967296L;
    for (i = 0; i < 4; i++) {
        result.imm.octets[i] = imm % 256;
        imm /= 256;
    }
    *out = result;
    return 1;
}

static inline int k3_bpf_encode_filter(struct sock_filter *out, unsigned int code,
                                       unsigned int jt, unsigned int jf, unsigned int k)
{
    int i;

    if (code > 65535 || jt > 255 || jf > 255 || k > 4294967295UL)
        return 0;
    out->code.octets[0] = code % 256;
    out->code.octets[1] = code / 256;
    out->jt.octets[0] = jt;
    out->jf.octets[0] = jf;
    for (i = 0; i < 4; i++) {
        out->k.octets[i] = k % 256;
        k /= 256;
    }
    return 1;
}

#endif

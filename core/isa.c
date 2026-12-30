#include "isa.h"

static unsigned decode_field(const trit_t *t, size_t pos, size_t width)
{
    unsigned value = 0;
    unsigned place = 1;

    for (size_t i = 0; i < width; ++i) {
        value += (unsigned)(t[pos + i] + 1) * place;
        place *= 3;
    }
    return value;
}

static int64_t decode_imm(const trit_t *t, size_t pos, size_t width)
{
    int64_t value = 0;

    for (size_t i = width; i > 0; --i) {
        value = value * 3 + t[pos + i - 1];
    }
    return value;
}

void k3_isa_decode(const bt_word *w, k3_isa_insn *out)
{
    out->opcode = decode_field(w->t, 0, 4);
    out->a = decode_field(w->t, 4, 2);
    out->b = decode_field(w->t, 6, 2);
    out->c = decode_field(w->t, 8, 2);
    out->imm = decode_imm(w->t, 10, K3_ISA_IMM_TRITS);
}

bool k3_isa_known(unsigned opcode)
{
    return opcode < (unsigned)K3_OPCODE_COUNT;
}

bool k3_isa_valid(const k3_isa_insn *in)
{
    bool valid_a = in->a < K3_ISA_REGISTER_COUNT;
    bool valid_b = in->b < K3_ISA_REGISTER_COUNT;

    switch (in->opcode) {
    case K3_OP_NOP:
    case K3_OP_HALT:
    case K3_OP_TRAP:
    case K3_OP_ERET:
        return true;
    case K3_OP_LDI:
    case K3_OP_ADDI:
    case K3_OP_SUBI:
    case K3_OP_SHLI:
    case K3_OP_SHRI:
    case K3_OP_CMPI:
    case K3_OP_LI:
    case K3_OP_JMP:
    case K3_OP_BRZ:
    case K3_OP_BRNZ:
    case K3_OP_BRN:
    case K3_OP_BRP:
    case K3_OP_SETVEC:
        return valid_a;
    case K3_OP_MOV:
    case K3_OP_NEG:
    case K3_OP_LOAD:
    case K3_OP_STORE:
        return valid_a && valid_b;
    case K3_OP_LDT:
    case K3_OP_STT:
        return valid_a && valid_b && in->imm >= 0 && in->imm <= 3;
    case K3_OP_ADD:
    case K3_OP_SUB:
    case K3_OP_MUL:
    case K3_OP_CMP:
    case K3_OP_SHL:
    case K3_OP_SHR:
        return valid_a && valid_b && in->c < K3_ISA_REGISTER_COUNT;
    default:
        return false;
    }
}

const char *k3_isa_mnemonic(unsigned opcode)
{
    static const char *const names[K3_OPCODE_COUNT] = {
        "NOP", "HALT", "MOV", "LDI", "ADD", "ADDI", "SUB", "SUBI",
        "NEG", "MUL", "CMP", "SHL", "SHLI", "SHR", "SHRI", "LOAD",
        "STORE", "JMP", "BRZ", "BRNZ", "BRN", "BRP", "TRAP", "LI",
        "CMPI", "ERET", "SETVEC", "LDT", "STT"
    };

    if (opcode >= (unsigned)K3_OPCODE_COUNT) {
        return NULL;
    }
    return names[opcode];
}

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

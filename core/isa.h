/*
 * K-Three ISA v1 instruction decoding (27-trit words).
 *
 * This module is part of the core library and performs no I/O.  It is shared
 * by the VM and by the host tools so that there is exactly one definition of
 * the instruction layout.
 *
 * Field encoding (see ISA.md):
 *   t[0..3]   opcode, 4 base-3 digits (0..80)
 *   t[4..5]   A register, base-3 digits
 *   t[6..7]   B register, base-3 digits
 *   t[8..9]   C register, base-3 digits
 *   t[10..26] immediate, balanced 17-trit value [-64570081 .. +64570081]
 *
 * Opcode and register fields are digits with trit = digit - 1.  The immediate
 * field is a balanced-ternary signed value.  Decoding never validates whether a
 * field is actually used by the opcode; that is the caller's job.
 */

#ifndef K3_ISA_H
#define K3_ISA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ternary.h"

#define K3_ISA_REGISTER_COUNT 8
#define K3_ISA_IMM_TRITS 17
#define K3_ISA_IMM_MAX INT64_C(64570081)
#define K3_ISA_IMM_MIN INT64_C(-64570081)

enum k3_opcode {
    K3_OP_NOP = 0,
    K3_OP_HALT = 1,
    K3_OP_MOV = 2,
    K3_OP_LDI = 3,
    K3_OP_ADD = 4,
    K3_OP_ADDI = 5,
    K3_OP_SUB = 6,
    K3_OP_SUBI = 7,
    K3_OP_NEG = 8,
    K3_OP_MUL = 9,
    K3_OP_CMP = 10,
    K3_OP_SHL = 11,
    K3_OP_SHLI = 12,
    K3_OP_SHR = 13,
    K3_OP_SHRI = 14,
    K3_OP_LOAD = 15,
    K3_OP_STORE = 16,
    K3_OP_JMP = 17,
    K3_OP_BRZ = 18,
    K3_OP_BRNZ = 19,
    K3_OP_BRN = 20,
    K3_OP_BRP = 21,
    K3_OP_TRAP = 22,
    K3_OP_LI = 23,
    K3_OP_CMPI = 24,
    K3_OP_ERET = 25,
    K3_OP_SETVEC = 26,
    K3_OP_LDT = 27,   /* LOAD TRYTE: rd = memory_tryte[ra] */
    K3_OP_STT = 28,   /* STORE TRYTE: memory_tryte[ra] = rd */
    K3_OPCODE_COUNT = 29
};

typedef struct k3_isa_insn {
    unsigned opcode; /* 0..80 */
    unsigned a;      /* decoded A field, 0..8 */
    unsigned b;      /* decoded B field, 0..8 */
    unsigned c;      /* decoded C field, 0..8 */
    int64_t imm;     /* sign-extended 17-trit immediate */
} k3_isa_insn;

/* Decode a word.  The input word must contain valid trits (-1, 0 or +1). */
void k3_isa_decode(const bt_word *w, k3_isa_insn *out);

/* True for every implemented opcode, false for reserved encodings. */
bool k3_isa_known(unsigned opcode);

/* Check the encoding only, independent of execution mode and machine state. */
bool k3_isa_valid(const k3_isa_insn *in);

/* Canonical uppercase mnemonic, or NULL for a reserved opcode. */
const char *k3_isa_mnemonic(unsigned opcode);

#endif /* K3_ISA_H */

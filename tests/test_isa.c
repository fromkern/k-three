/* Decoder tests for isa.h / isa.c. */

#include "isa.h"
#include "ternary.h"

#include <stdio.h>
#include <string.h>

static int checks;
static int failures;

static void check(int condition, const char *what)
{
    ++checks;
    if (!condition) {
        ++failures;
        fprintf(stderr, "FAIL: %s\n", what);
    }
}

/* Encode a register/opcode field the way the assembler does: trit = digit - 1. */
static void put_digits(trit_t *t, unsigned value, size_t width)
{
    unsigned place = 1;

    for (size_t i = 0; i < width; ++i) {
        t[i] = (trit_t)((int)((value / place) % 3u) - 1);
        place *= 3;
    }
}

int main(void)
{
    /* Field layout: opcode t[0..3], A t[4..5], B t[6..7], C t[8..9],
     * immediate t[10..26].  Build the reference encodings with put_digits. */
    bt_word w;
    k3_isa_insn in;

    bt_word_zero(&w);
    put_digits(&w.t[0], K3_OP_HALT, 4);
    put_digits(&w.t[4], 4, 2);
    put_digits(&w.t[6], 4, 2);
    put_digits(&w.t[8], 4, 2);
    k3_isa_decode(&w, &in);
    check(in.opcode == K3_OP_HALT, "HALT opcode");
    check(in.a == 4 && in.b == 4 && in.c == 4, "HALT unused register fields");
    check(in.imm == 0, "HALT immediate is zero");

    bt_word_zero(&w);
    put_digits(&w.t[0], K3_OP_ADD, 4);
    put_digits(&w.t[4], 3, 2);
    put_digits(&w.t[6], 1, 2);
    put_digits(&w.t[8], 2, 2);
    k3_isa_decode(&w, &in);
    check(in.opcode == K3_OP_ADD, "ADD opcode");
    check(in.a == 3 && in.b == 1 && in.c == 2, "ADD r3, r1, r2 registers");

    bt_word_zero(&w);
    put_digits(&w.t[0], K3_OP_LDI, 4);
    put_digits(&w.t[4], 1, 2);
    check(bt_from_i64(6, &w.t[10], K3_ISA_IMM_TRITS),
          "LDI #6 immediate encodes");
    k3_isa_decode(&w, &in);
    check(in.opcode == K3_OP_LDI && in.a == 1, "LDI r1 opcode/register");
    check(in.imm == 6, "LDI r1, #6 immediate");

    bt_word_zero(&w);
    put_digits(&w.t[0], K3_OP_BRNZ, 4);
    put_digits(&w.t[4], 1, 2);
    put_digits(&w.t[6], 2, 2);
    check(bt_from_i64(-2, &w.t[10], K3_ISA_IMM_TRITS),
          "BRNZ #-2 immediate encodes");
    k3_isa_decode(&w, &in);
    check(in.opcode == K3_OP_BRNZ && in.a == 1 && in.b == 2,
          "BRNZ r1, #-2 fields");
    check(in.imm == -2, "BRNZ r1, #-2 immediate");

    /* Every register field value decodes in 0..8. */
    for (unsigned reg = 0; reg <= 8; ++reg) {
        bt_word_zero(&w);
        put_digits(&w.t[0], K3_OP_NOP, 4);
        put_digits(&w.t[4], reg, 2);
        put_digits(&w.t[6], reg, 2);
        put_digits(&w.t[8], reg, 2);
        k3_isa_decode(&w, &in);
        check(in.a == reg && in.b == reg && in.c == reg,
              "register field decodes 0..8");
    }

    /* Every opcode value decodes in 0..K3_OPCODE_COUNT-1. */
    for (unsigned opcode = 0; opcode < K3_OPCODE_COUNT; ++opcode) {
        bt_word_zero(&w);
        put_digits(&w.t[0], opcode, 4);
        k3_isa_decode(&w, &in);
        check(in.opcode == opcode, "opcode field decodes 0..28");
    }

    /* A reserved opcode digit (e.g. 40) still round-trips through the field. */
    bt_word_zero(&w);
    put_digits(&w.t[0], 40, 4);
    k3_isa_decode(&w, &in);
    check(in.opcode == 40, "reserved opcode digit decodes");

    /* The immediate is a balanced 17-trit value over its whole range. */
    {
        static const int64_t samples[] = {
            0, 1, -1, 2, -2, 3, -3, 13, -13, 40, -40, 41, -41,
            9841, -9841, 1000000, -1000000,
            K3_ISA_IMM_MAX, K3_ISA_IMM_MIN,
            K3_ISA_IMM_MAX - 1, K3_ISA_IMM_MIN + 1
        };

        for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) {
            bt_word_zero(&w);
            put_digits(&w.t[0], K3_OP_LDI, 4);
            check(bt_from_i64(samples[i], &w.t[10], K3_ISA_IMM_TRITS),
                  "17-trit immediate encodes");
            k3_isa_decode(&w, &in);
            check(in.imm == samples[i], "17-trit immediate decodes");
        }

        trit_t tmp[K3_ISA_IMM_TRITS];
        check(!bt_from_i64(K3_ISA_IMM_MAX + 1, tmp, K3_ISA_IMM_TRITS),
              "IMM_MAX+1 does not fit in 17 trits");
        check(!bt_from_i64(K3_ISA_IMM_MIN - 1, tmp, K3_ISA_IMM_TRITS),
              "IMM_MIN-1 does not fit in 17 trits");
    }

    /* Opcodes 0..28 are known and have mnemonics; 29 is unknown. */
    check(k3_isa_known(K3_OP_NOP), "0 is known");
    check(k3_isa_known(K3_OP_CMPI), "24 is known");
    check(k3_isa_known(K3_OP_ERET), "25 is known (ERET)");
    check(k3_isa_known(K3_OP_SETVEC), "26 is known (SETVEC)");
    check(k3_isa_known(K3_OP_LDT), "27 is known (LDT)");
    check(k3_isa_known(K3_OP_STT), "28 is known (STT)");
    check(!k3_isa_known(K3_OPCODE_COUNT), "29 is unknown");
    check(k3_isa_mnemonic(K3_OPCODE_COUNT) == NULL, "29 has no mnemonic");

    /* Spellings match ISA.md. */
    check(k3_isa_mnemonic(K3_OP_NOP) != NULL &&
          k3_isa_mnemonic(K3_OP_NOP)[0] == 'N', "NOP mnemonic");
    check(k3_isa_mnemonic(K3_OP_CMPI) != NULL &&
          k3_isa_mnemonic(K3_OP_CMPI)[0] == 'C', "CMPI mnemonic");
    check(k3_isa_mnemonic(K3_OP_ERET) != NULL &&
          strcmp(k3_isa_mnemonic(K3_OP_ERET), "ERET") == 0, "ERET mnemonic");
    check(k3_isa_mnemonic(K3_OP_SETVEC) != NULL &&
          strcmp(k3_isa_mnemonic(K3_OP_SETVEC), "SETVEC") == 0, "SETVEC mnemonic");
    check(k3_isa_mnemonic(K3_OP_LDT) != NULL &&
          strcmp(k3_isa_mnemonic(K3_OP_LDT), "LDT") == 0, "LDT mnemonic");
    check(k3_isa_mnemonic(K3_OP_STT) != NULL &&
          strcmp(k3_isa_mnemonic(K3_OP_STT), "STT") == 0, "STT mnemonic");
    for (unsigned op = 0; op < K3_OPCODE_COUNT; ++op) {
        check(k3_isa_mnemonic(op) != NULL, "known opcode has a mnemonic");
    }

    printf("test_isa: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

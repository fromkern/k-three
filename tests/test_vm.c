#include "vm.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "isa.h"
#define K3_BOOT_LAST_WORD (K3_VM_MEMORY_WORDS - 1)

enum {
    OP_NOP = 0,
    OP_HALT = 1,
    OP_MOV = 2,
    OP_LDI = 3,
    OP_ADD = 4,
    OP_ADDI = 5,
    OP_SUB = 6,
    OP_SUBI = 7,
    OP_NEG = 8,
    OP_MUL = 9,
    OP_CMP = 10,
    OP_SHL = 11,
    OP_SHLI = 12,
    OP_SHR = 13,
    OP_SHRI = 14,
    OP_LOAD = 15,
    OP_STORE = 16,
    OP_JMP = 17,
    OP_BRZ = 18,
    OP_BRNZ = 19,
    OP_BRN = 20,
    OP_BRP = 21,
    OP_TRAP = 22,
    OP_LI = 23,
    OP_CMPI = 24,
    OP_ERET = 25,
    OP_SETVEC = 26,
    OP_LDT = 27,
    OP_STT = 28
};

static unsigned long checks;
static unsigned long failures;

static void report_failure(const char *file, int line, const char *message)
{
    ++failures;
    if (failures <= 40) {
        fprintf(stderr, "FAIL %s:%d: %s\n", file, line, message);
    }
}

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++checks;                                                            \
        if (!(cond)) {                                                       \
            report_failure(__FILE__, __LINE__, #cond);                       \
        }                                                                    \
    } while (0)

#define CHECK_EQ_I64(got, want)                                              \
    do {                                                                     \
        int64_t got_ = (int64_t)(got);                                        \
        int64_t want_ = (int64_t)(want);                                      \
        ++checks;                                                            \
        if (got_ != want_) {                                                  \
            ++failures;                                                      \
            if (failures <= 40) {                                            \
                fprintf(stderr,                                              \
                        "FAIL %s:%d: %s == %" PRId64 ", want %" PRId64 "\n", \
                        __FILE__, __LINE__, #got, got_, want_);              \
            }                                                                \
        }                                                                    \
    } while (0)

static int64_t word_i64(const bt_word *w)
{
    int64_t value = 0;

    (void)bt_word_to_i64(w, &value);
    return value;
}

static bt_word make_word(int64_t value)
{
    bt_word w;

    if (!bt_word_from_i64(value, &w)) {
        bt_word_zero(&w);
    }
    return w;
}

static void set_base3(trit_t *t, size_t width, unsigned value)
{
    for (size_t i = 0; i < width; ++i) {
        t[i] = (trit_t)((int)(value % 3u) - 1);
        value /= 3u;
    }
}

static bt_word encode_none(unsigned opcode)
{
    bt_word w;

    bt_word_zero(&w);
    set_base3(w.t, 4, opcode);
    return w;
}

static bt_word encode_a(unsigned opcode, unsigned a)
{
    bt_word w;

    bt_word_zero(&w);
    set_base3(w.t, 4, opcode);
    set_base3(&w.t[4], 2, a);
    return w;
}

static bt_word encode_r2(unsigned opcode, unsigned a, unsigned b)
{
    bt_word w;

    bt_word_zero(&w);
    set_base3(w.t, 4, opcode);
    set_base3(&w.t[4], 2, a);
    set_base3(&w.t[6], 2, b);
    return w;
}

static bt_word encode_r3(unsigned opcode, unsigned a, unsigned b, unsigned c)
{
    bt_word w;

    bt_word_zero(&w);
    set_base3(w.t, 4, opcode);
    set_base3(&w.t[4], 2, a);
    set_base3(&w.t[6], 2, b);
    set_base3(&w.t[8], 2, c);
    return w;
}

static bt_word encode_imm(unsigned opcode, unsigned a, int64_t immediate)
{
    bt_word w;

    bt_word_zero(&w);
    set_base3(w.t, 4, opcode);
    set_base3(&w.t[4], 2, a);
    (void)bt_from_i64(immediate, &w.t[10], K3_ISA_IMM_TRITS);
    return w;
}

static bt_word encode_imm_none(unsigned opcode, int64_t immediate)
{
    bt_word w;

    bt_word_zero(&w);
    set_base3(w.t, 4, opcode);
    (void)bt_from_i64(immediate, &w.t[10], K3_ISA_IMM_TRITS);
    return w;
}

static void load_program(k3_vm *vm, const bt_word *program, size_t count)
{
    k3_vm_destroy(vm);
    k3_vm_init(vm, NULL);
    CHECK(k3_vm_load(vm, program, count, 0));
}

static k3_vm_status run_to_stop(k3_vm *vm)
{
    uint64_t executed = 0;
    k3_vm_status status = k3_vm_run(vm, 100000, &executed);

    CHECK(status != K3_VM_RUNNING);
    CHECK(executed > 0);
    return status;
}

static void check_reg(const k3_vm *vm, unsigned index, int64_t want)
{
    CHECK(index < K3_VM_REGISTER_COUNT);
    CHECK(bt_valid(vm->regs[index].t, K3_TRITS));
    CHECK_EQ_I64(word_i64(&vm->regs[index]), want);
}

static bt_word memory_word(const k3_vm *vm, k3_addr address)
{
    bt_word word;
    bt_word_zero(&word);
    CHECK(k3_vm_get_mem(vm, address, &word));
    return word;
}

static int64_t memory_value(const k3_vm *vm, k3_addr address)
{
    bt_word word = memory_word(vm, address);
    return word_i64(&word);
}

static int64_t memory_tryte(const k3_vm *vm, k3_addr address, unsigned slot)
{
    bt_word word = memory_word(vm, address);
    return bt_word_tryte_value(&word, slot);
}

static void check_mem(const k3_vm *vm, k3_addr address, int64_t want)
{
    CHECK(address <= K3_BOOT_LAST_WORD);
    bt_word word = memory_word(vm, address);
    CHECK(bt_valid(word.t, K3_TRITS));
    CHECK_EQ_I64(word_i64(&word), want);
}

static void check_halt(const k3_vm *vm, k3_addr stop_pc)
{
    CHECK_EQ_I64(k3_vm_get_status(vm), K3_VM_HALTED);
    CHECK_EQ_I64(k3_vm_trap_reason(vm), K3_TRAP_NONE);
    CHECK_EQ_I64(k3_vm_trap_code(vm), 0);
    CHECK_EQ_I64(k3_vm_stop_pc(vm), stop_pc);
}

static void check_trap(const k3_vm *vm, k3_trap_reason reason,
                       int32_t code, k3_addr stop_pc)
{
    CHECK_EQ_I64(k3_vm_get_status(vm), K3_VM_TRAPPED);
    CHECK_EQ_I64(k3_vm_trap_reason(vm), reason);
    CHECK_EQ_I64(k3_vm_trap_code(vm), code);
    CHECK_EQ_I64(k3_vm_stop_pc(vm), stop_pc);
}

static void test_encoding_examples(void)
{
    /* Layout: opcode t[0..3], A t[4..5], B t[6..7], C t[8..9],
     * immediate t[10..26]. */
    static const trit_t halt_expected[K3_TRITS] =
        { 0, -1, -1, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
          0, 0, 0, 0, 0, 0, 0, 0, 0 };
    static const trit_t add_expected[K3_TRITS] =
        { 0, 0, -1, -1, -1, 0, 0, -1, 1, -1, 0, 0, 0, 0, 0, 0, 0, 0,
          0, 0, 0, 0, 0, 0, 0, 0, 0 };
    static const trit_t ldi_expected[K3_TRITS] =
        { -1, 0, -1, -1, 0, -1, 0, 0, 0, 0, 0, -1, 1, 0, 0, 0, 0, 0,
          0, 0, 0, 0, 0, 0, 0, 0, 0 };
    static const trit_t brnz_expected[K3_TRITS] =
        { 0, -1, 1, -1, 0, -1, 0, 0, 0, 0, 1, -1, 0, 0, 0, 0, 0, 0,
          0, 0, 0, 0, 0, 0, 0, 0, 0 };

    bt_word halt = encode_none(OP_HALT);
    bt_word add = encode_r3(OP_ADD, 3, 1, 2);
    bt_word ldi = encode_imm(OP_LDI, 1, 6);
    bt_word brnz = encode_imm(OP_BRNZ, 1, -2);

    for (size_t i = 0; i < K3_TRITS; ++i) {
        CHECK_EQ_I64(halt.t[i], halt_expected[i]);
        CHECK_EQ_I64(add.t[i], add_expected[i]);
        CHECK_EQ_I64(ldi.t[i], ldi_expected[i]);
        CHECK_EQ_I64(brnz.t[i], brnz_expected[i]);
    }
}

static void test_init_and_accessors(void)
{
    k3_vm vm = {0};
    bt_word out;
    bt_word value = make_word(123);

    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);

    CHECK_EQ_I64(k3_vm_get_status(&vm), K3_VM_RUNNING);
    CHECK_EQ_I64(k3_vm_trap_reason(&vm), K3_TRAP_NONE);
    CHECK_EQ_I64(k3_vm_trap_code(&vm), 0);
    CHECK_EQ_I64(k3_vm_pc(&vm), 0);
    CHECK_EQ_I64(k3_vm_last_pc(&vm), 0);
    CHECK_EQ_I64(k3_vm_stop_pc(&vm), 0);
    CHECK_EQ_I64(k3_vm_instruction_count(&vm), 0);
    CHECK(vm.callbacks.user == NULL);
    CHECK(vm.callbacks.on_step == NULL);
    CHECK(vm.callbacks.on_stop == NULL);

    for (unsigned i = 0; i < K3_VM_REGISTER_COUNT; ++i) {
        check_reg(&vm, i, 0);
    }
    for (size_t i = 0; i < K3_VM_MEMORY_WORDS; ++i) {
        CHECK_EQ_I64(memory_value(&vm, i), 0);
    }

    CHECK(k3_vm_set_reg(&vm, 7, &value));
    CHECK(k3_vm_get_reg(&vm, 7, &out));
    CHECK_EQ_I64(word_i64(&out), 123);
    CHECK(!k3_vm_set_reg(&vm, 8, &value));
    CHECK(!k3_vm_get_reg(&vm, 8, &out));
    CHECK(!k3_vm_get_reg(&vm, 0, NULL));
    CHECK(!k3_vm_set_reg(&vm, 0, NULL));

    bt_word bad = value;
    bad.t[0] = 2;
    CHECK(!k3_vm_set_reg(&vm, 0, &bad));
    check_reg(&vm, 0, 0);

    CHECK(!k3_vm_get_mem(&vm, K3_VM_MEMORY_WORDS, &out));
    CHECK(!k3_vm_set_mem(&vm, K3_VM_MEMORY_WORDS, &value));
    CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD, &value));
    CHECK(k3_vm_get_mem(&vm, K3_BOOT_LAST_WORD, &out));
    CHECK_EQ_I64(word_i64(&out), 123);
    CHECK(!k3_vm_set_mem(&vm, 0, &bad));

    /* Tryte-addressed access across the base window. */
    CHECK_EQ_I64(k3_vm_memory_words(&vm), K3_VM_MEMORY_WORDS);
    CHECK_EQ_I64(K3_VM_MEMORY_TRYTES, K3_VM_MEMORY_WORDS * 3);
    CHECK(k3_vm_set_tryte(&vm, 0, K3_TRYTE_MIN));
    {
        tryte_t t = 0;
        CHECK(k3_vm_get_tryte(&vm, 0, &t));
        CHECK_EQ_I64(t, K3_TRYTE_MIN);
        CHECK(k3_vm_set_tryte(&vm, 1, K3_TRYTE_MAX));
        CHECK(k3_vm_get_tryte(&vm, 1, &t));
        CHECK_EQ_I64(t, K3_TRYTE_MAX);
        CHECK(k3_vm_set_tryte(&vm, 2, 1));
        CHECK(k3_vm_get_tryte(&vm, 2, &t));
        CHECK_EQ_I64(t, 1);
        CHECK_EQ_I64(memory_value(&vm, 0),
                     K3_TRYTE_MIN + K3_TRYTE_MAX * INT64_C(19683) +
                     INT64_C(387420489));

        /* Highest base-window tryte and one past it. */
        CHECK(k3_vm_set_tryte(&vm, K3_VM_MEMORY_TRYTES - 1, -1));
        CHECK(k3_vm_get_tryte(&vm, K3_VM_MEMORY_TRYTES - 1, &t));
        CHECK_EQ_I64(t, -1);
        CHECK(!k3_vm_set_tryte(&vm, K3_VM_MEMORY_TRYTES, 0));
        CHECK(!k3_vm_get_tryte(&vm, K3_VM_MEMORY_TRYTES, &t));

        CHECK(!k3_vm_set_tryte(&vm, 0, K3_TRYTE_MAX + 1));
        CHECK(!k3_vm_set_tryte(&vm, 0, K3_TRYTE_MIN - 1));
    }

    /* The former extended window is now an ordinary sparse MMU mapping. */
    CHECK(!k3_vm_map_page(&vm, 0, 0, 0, K3_MEM_RWX));
    CHECK(!k3_vm_map_page(&vm, 0, K3_ADDRESS_SPACE_WORDS, 0, K3_MEM_RWX));
    const k3_addr page = (199999 / K3_PAGE_WORDS) * K3_PAGE_WORDS;
    CHECK(k3_vm_map_page(&vm, 0, page, page, K3_MEM_RWX | K3_MEM_USER));
    CHECK_EQ_I64(k3_vm_memory_words(&vm), K3_VM_MEMORY_WORDS + K3_PAGE_WORDS);
    bt_word ext_val = make_word(K3_WORD_MAX);
    CHECK(k3_vm_set_mem(&vm, 199999, &ext_val));
    bt_word ext_out;
    CHECK(k3_vm_get_mem(&vm, 199999, &ext_out));
    CHECK_EQ_I64(word_i64(&ext_out), K3_WORD_MAX);
    CHECK(!k3_vm_get_mem(&vm, page + K3_PAGE_WORDS, &ext_out));
    CHECK(!k3_vm_set_mem(&vm, page + K3_PAGE_WORDS, &ext_val));
    CHECK(k3_vm_set_tryte(&vm, 200000 * 3 - 1, -1));
    {
        tryte_t t = 0;
        CHECK(k3_vm_get_tryte(&vm, 200000 * 3 - 1, &t));
        CHECK_EQ_I64(t, -1);
        CHECK(!k3_vm_set_tryte(&vm, (page + K3_PAGE_WORDS) * 3, 0));
    }
    CHECK(k3_vm_unmap_page(&vm, 0, page));
    CHECK_EQ_I64(k3_vm_memory_words(&vm), K3_VM_MEMORY_WORDS);
    CHECK(!k3_vm_get_mem(&vm, 199999, &ext_out));

    CHECK(k3_vm_set_pc(&vm, K3_BOOT_LAST_WORD));
    CHECK_EQ_I64(k3_vm_pc(&vm), K3_BOOT_LAST_WORD);
    CHECK(!k3_vm_set_pc(&vm, K3_VM_MEMORY_WORDS));
    CHECK_EQ_I64(k3_vm_pc(&vm), K3_BOOT_LAST_WORD);

    bt_word program[3] = {
        make_word(1), make_word(2), make_word(3)
    };
    CHECK(k3_vm_load(&vm, program, 3, K3_BOOT_LAST_WORD - 2));
    check_mem(&vm, K3_BOOT_LAST_WORD - 2, 1);
    check_mem(&vm, K3_BOOT_LAST_WORD - 1, 2);
    check_mem(&vm, K3_BOOT_LAST_WORD, 3);
    CHECK(!k3_vm_load(&vm, program, 3, K3_ADDRESS_MAX - 1));

    bt_word bad_program[3] = {
        make_word(5), make_word(6), make_word(7)
    };
    bad_program[1].t[4] = 3;
    CHECK(!k3_vm_load(&vm, bad_program, 3, 10));
    check_mem(&vm, 10, 0);
    check_mem(&vm, 11, 0);
    check_mem(&vm, 12, 0);
    CHECK(!k3_vm_load(&vm, NULL, 1, 0));
    CHECK(k3_vm_load(&vm, NULL, 0, K3_VM_MEMORY_WORDS));

    CHECK(k3_vm_set_reg(&vm, 0, &value));
    CHECK(k3_vm_set_pc(&vm, 5));
    vm.instruction_count = 9;
    vm.status = K3_VM_TRAPPED;
    vm.trap_reason = K3_TRAP_MEMORY;
    vm.trap_code = 5;
    vm.stop_pc = 7;
    vm.last_pc = 6;

    k3_vm_reset(&vm);
    CHECK_EQ_I64(k3_vm_get_status(&vm), K3_VM_RUNNING);
    CHECK_EQ_I64(k3_vm_trap_reason(&vm), K3_TRAP_NONE);
    CHECK_EQ_I64(k3_vm_trap_code(&vm), 0);
    CHECK_EQ_I64(k3_vm_pc(&vm), 0);
    CHECK_EQ_I64(k3_vm_last_pc(&vm), 0);
    CHECK_EQ_I64(k3_vm_stop_pc(&vm), 0);
    CHECK_EQ_I64(k3_vm_instruction_count(&vm), 0);
    check_reg(&vm, 0, 0);
    check_mem(&vm, K3_BOOT_LAST_WORD - 2, 1);

    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    check_mem(&vm, K3_BOOT_LAST_WORD - 2, 0);
    k3_vm_destroy(&vm);
}

static void test_mov_ldi_neg_li(void)
{
    bt_word program[8] = {
        encode_imm(OP_LDI, 0, -40),
        encode_r2(OP_MOV, 1, 0),
        encode_r2(OP_NEG, 2, 1),
        encode_imm(OP_LI, 3, 0),
        make_word(K3_WORD_MAX),
        encode_imm(OP_LI, 4, 0),
        make_word(K3_WORD_MIN),
        encode_none(OP_HALT)
    };
    k3_vm vm = {0};

    load_program(&vm, program, 8);
    run_to_stop(&vm);
    check_halt(&vm, 7);
    check_reg(&vm, 0, -40);
    check_reg(&vm, 1, -40);
    check_reg(&vm, 2, 40);
    check_reg(&vm, 3, K3_WORD_MAX);
    check_reg(&vm, 4, K3_WORD_MIN);
    CHECK_EQ_I64(k3_vm_instruction_count(&vm), 6);
    CHECK_EQ_I64(k3_vm_last_pc(&vm), 7);
    CHECK_EQ_I64(k3_vm_pc(&vm), 8);

    /* LDI carries the full 17-trit immediate range. */
    {
        bt_word wide[4] = {
            encode_imm(OP_LDI, 0, K3_ISA_IMM_MAX),
            encode_imm(OP_LDI, 1, K3_ISA_IMM_MIN),
            encode_imm(OP_LDI, 2, 1000000),
            encode_none(OP_HALT)
        };
        load_program(&vm, wide, 4);
        run_to_stop(&vm);
        check_halt(&vm, 3);
        check_reg(&vm, 0, K3_ISA_IMM_MAX);
        check_reg(&vm, 1, K3_ISA_IMM_MIN);
        check_reg(&vm, 2, 1000000);
    }
    k3_vm_destroy(&vm);
}

static void test_alu(void)
{
    bt_word program[12] = {
        encode_imm(OP_LDI, 0, 40),
        encode_imm(OP_LDI, 1, 2),
        encode_r3(OP_ADD, 2, 0, 1),
        encode_r3(OP_SUB, 3, 0, 1),
        encode_r3(OP_MUL, 4, 1, 1),
        encode_r3(OP_CMP, 5, 1, 0),
        encode_r3(OP_CMP, 6, 0, 1),
        encode_imm(OP_CMPI, 1, 2),
        encode_imm(OP_ADDI, 2, -40),
        encode_imm(OP_SUBI, 3, -2),
        encode_r2(OP_NEG, 7, 0),
        encode_none(OP_HALT)
    };
    k3_vm vm = {0};

    load_program(&vm, program, 12);
    run_to_stop(&vm);
    check_halt(&vm, 11);
    check_reg(&vm, 0, 40);
    check_reg(&vm, 1, 0);
    check_reg(&vm, 2, 2);
    check_reg(&vm, 3, 40);
    check_reg(&vm, 4, 4);
    check_reg(&vm, 5, -1);
    check_reg(&vm, 6, 1);
    check_reg(&vm, 7, -40);
    CHECK_EQ_I64(k3_vm_instruction_count(&vm), 12);

    {
        bt_word compare_program[4] = {
            encode_imm(OP_LDI, 0, 0),
            encode_imm(OP_CMPI, 0, -40),
            encode_imm(OP_CMPI, 0, 40),
            encode_none(OP_HALT)
        };

        load_program(&vm, compare_program, 4);
        run_to_stop(&vm);
        check_halt(&vm, 3);
        check_reg(&vm, 0, -1);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 4);
    }

    /* 27-trit boundary arithmetic that does not overflow. */
    {
        bt_word boundary[6] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MAX),
            encode_imm(OP_LI, 1, 0),
            make_word(K3_WORD_MIN),
            encode_r3(OP_ADD, 2, 0, 1),
            encode_none(OP_HALT)
        };
        load_program(&vm, boundary, 6);
        run_to_stop(&vm);
        check_halt(&vm, 5);
        check_reg(&vm, 2, 0);
    }
    k3_vm_destroy(&vm);
}

static void test_shifts(void)
{
    {
        bt_word program[7] = {
            encode_imm(OP_LDI, 0, 5),
            encode_imm(OP_LDI, 1, 1),
            encode_r3(OP_SHR, 2, 0, 1),
            encode_r3(OP_SHL, 3, 0, 1),
            encode_imm(OP_SHRI, 0, 1),
            encode_imm(OP_SHLI, 0, 3),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 7);
        run_to_stop(&vm);
        check_halt(&vm, 6);
        check_reg(&vm, 0, 54);
        check_reg(&vm, 1, 1);
        check_reg(&vm, 2, 2);
        check_reg(&vm, 3, 15);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 7);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[4] = {
            encode_imm(OP_LDI, 0, 5),
            encode_imm(OP_SHLI, 0, 0),
            encode_imm(OP_SHRI, 0, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_halt(&vm, 3);
        check_reg(&vm, 0, 5);
            k3_vm_destroy(&vm);
    }

    /* 3^26 is the largest single-trit shift that still fits a 27-trit word. */
    {
        bt_word program[3] = {
            encode_imm(OP_LDI, 0, 1),
            encode_imm(OP_SHLI, 0, K3_TRITS - 1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_halt(&vm, 2);
        check_reg(&vm, 0, INT64_C(2541865828329));
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[4] = {
            encode_imm(OP_LI, 0, 0),
            make_word(-5),
            encode_imm(OP_SHRI, 0, 1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_halt(&vm, 3);
        check_reg(&vm, 0, -2);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[4] = {
            encode_imm(OP_LI, 0, 0),
            make_word(9841),
            encode_imm(OP_SHRI, 0, 8),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_halt(&vm, 3);
        check_reg(&vm, 0, 1);
            k3_vm_destroy(&vm);
    }
}

static void test_memory(void)
{
    {
        bt_word program[7] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_BOOT_LAST_WORD),
            encode_imm(OP_LI, 1, 0),
            make_word(-5),
            encode_r2(OP_STORE, 1, 0),
            encode_r2(OP_LOAD, 2, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 7);
        run_to_stop(&vm);
        check_halt(&vm, 6);
        check_mem(&vm, K3_BOOT_LAST_WORD, -5);
        check_reg(&vm, 2, -5);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 5);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[7] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_BOOT_LAST_WORD),
            encode_imm(OP_LI, 1, 0),
            make_word(7),
            encode_r2(OP_STORE, 1, 0),
            encode_r2(OP_LOAD, 0, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 7);
        run_to_stop(&vm);
        check_halt(&vm, 6);
        check_mem(&vm, K3_BOOT_LAST_WORD, 7);
        check_reg(&vm, 0, 7);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[4] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_BOOT_LAST_WORD),
            encode_r2(OP_STORE, 0, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_halt(&vm, 3);
        check_mem(&vm, K3_BOOT_LAST_WORD, K3_BOOT_LAST_WORD);
        check_reg(&vm, 0, K3_BOOT_LAST_WORD);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[5] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_VM_MEMORY_WORDS),
            encode_imm(OP_LDI, 1, 7),
            encode_r2(OP_LOAD, 1, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 5);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_MEMORY, 0, 3);
        check_reg(&vm, 0, K3_VM_MEMORY_WORDS);
        check_reg(&vm, 1, 7);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 3);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[5] = {
            encode_imm(OP_LI, 0, 0),
            make_word(-1),
            encode_imm(OP_LI, 1, 0),
            make_word(7),
            encode_r2(OP_STORE, 1, 0)
        };
        k3_vm vm = {0};
        bt_word sentinel = make_word(123);

        load_program(&vm, program, 5);
        CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD, &sentinel));
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_MEMORY, 0, 4);
        check_mem(&vm, K3_BOOT_LAST_WORD, 123);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 3);
            k3_vm_destroy(&vm);
    }

    {
        bt_word halt_word = encode_none(OP_HALT);
        int64_t halt_value = word_i64(&halt_word);
        bt_word program[7] = {
            encode_imm(OP_LDI, 0, 4),
            encode_imm(OP_LI, 1, 0),
            make_word(halt_value),
            encode_r2(OP_STORE, 1, 0),
            encode_none(OP_NOP),
            encode_imm(OP_LDI, 2, 7),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 7);
        run_to_stop(&vm);
        check_halt(&vm, 4);
        check_mem(&vm, 4, halt_value);
        check_reg(&vm, 2, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 4);
            k3_vm_destroy(&vm);
    }
}

static void test_tryte_memory(void)
{
    /* STT/LDT use a linear tryte address: word * 3 + slot. */
    {
        bt_word program[10] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_VM_MEMORY_TRYTES - 1),
            encode_imm(OP_LI, 1, 0),
            make_word(K3_TRYTE_MIN),
            encode_r2(OP_STT, 1, 0),
            encode_r2(OP_LDT, 2, 0),
            encode_imm(OP_LI, 3, 0),
            make_word(K3_VM_MEMORY_TRYTES),
            encode_r2(OP_LDT, 4, 3),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 10);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_MEMORY, 0, 8);
        check_reg(&vm, 2, K3_TRYTE_MIN);
        check_reg(&vm, 4, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 6);
        CHECK_EQ_I64(memory_tryte(&vm, K3_BOOT_LAST_WORD, 2),
                     K3_TRYTE_MIN);
        CHECK_EQ_I64(memory_tryte(&vm, K3_BOOT_LAST_WORD, 0), 0);
            k3_vm_destroy(&vm);
    }

    /* Writing all three trytes reconstructs the full 27-trit word. */
    {
        bt_word program[10] = {
            encode_imm(OP_LDI, 0, 0),
            encode_imm(OP_LDI, 1, K3_TRYTE_MAX),
            encode_r2(OP_STT, 1, 0),
            encode_imm(OP_LDI, 0, 1),
            encode_r2(OP_STT, 1, 0),
            encode_imm(OP_LDI, 0, 2),
            encode_r2(OP_STT, 1, 0),
            encode_imm(OP_LDI, 0, 0),
            encode_r2(OP_LDT, 2, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 10);
        run_to_stop(&vm);
        check_halt(&vm, 9);
        check_reg(&vm, 2, K3_TRYTE_MAX); /* slot 0 only */
        CHECK_EQ_I64(memory_value(&vm, 0), K3_WORD_MAX);
            k3_vm_destroy(&vm);
    }

    /* A tryte value outside [-9841..9841] traps as overflow. */
    {
        bt_word program[5] = {
            encode_imm(OP_LDI, 0, 0),
            encode_imm(OP_LI, 1, 0),
            make_word(K3_TRYTE_MAX + 1),
            encode_r2(OP_STT, 1, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 5);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 3);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 3);
        CHECK_EQ_I64(memory_value(&vm, 2), K3_TRYTE_MAX + 1);
            k3_vm_destroy(&vm);
    }

    /* With an extended window, LDT/STT reach trytes past the base array. */
    {
        bt_word program[7] = {
            encode_imm(OP_LI, 0, 0),
            make_word(20000), /* word 6666, slot 2 */
            encode_imm(OP_LDI, 1, -7),
            encode_r2(OP_STT, 1, 0),
            encode_r2(OP_LDT, 2, 0),
            encode_r2(OP_STT, 1, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        k3_vm_destroy(&vm);
        k3_vm_init(&vm, NULL);
        CHECK(k3_vm_map_page(&vm, 0, 6561, 6561, K3_MEM_RWX | K3_MEM_USER));
        CHECK(k3_vm_load(&vm, program, 7, 0));
        run_to_stop(&vm);
        check_halt(&vm, 6);
        check_reg(&vm, 2, -7);
        {
            tryte_t t = 0;
            CHECK(k3_vm_get_tryte(&vm, 20000, &t));
            CHECK_EQ_I64(t, -7);
        }
        CHECK(k3_vm_unmap_page(&vm, 0, 6561));
            k3_vm_destroy(&vm);
    }
}

static void test_branch_case(unsigned opcode, int64_t value, bool taken)
{
    bt_word program[4] = {
        encode_imm(OP_LDI, 0, value),
        encode_imm(opcode, 0, 1),
        encode_imm(OP_LDI, 1, 9),
        encode_none(OP_HALT)
    };
    k3_vm vm = {0};

    load_program(&vm, program, 4);
    run_to_stop(&vm);
    check_halt(&vm, 3);
    check_reg(&vm, 0, value);
    check_reg(&vm, 1, taken ? 0 : 9);
    k3_vm_destroy(&vm);
}

static void test_control_flow(void)
{
    {
        bt_word program[4] = {
            encode_imm(OP_LDI, 0, 3),
            encode_imm(OP_ADDI, 0, -1),
            encode_imm(OP_BRNZ, 0, -2),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_halt(&vm, 3);
        check_reg(&vm, 0, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 8);
            k3_vm_destroy(&vm);
    }

    test_branch_case(OP_BRZ, 0, true);
    test_branch_case(OP_BRZ, 1, false);
    test_branch_case(OP_BRNZ, 0, false);
    test_branch_case(OP_BRNZ, 1, true);
    test_branch_case(OP_BRN, -1, true);
    test_branch_case(OP_BRN, 0, false);
    test_branch_case(OP_BRP, 1, true);
    test_branch_case(OP_BRP, 0, false);

    {
        bt_word program[3] = {
            encode_imm(OP_LDI, 0, 0),
            encode_imm(OP_BRZ, 0, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_halt(&vm, 2);
        check_reg(&vm, 0, 0);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[3] = {
            encode_imm(OP_LDI, 0, 0),
            encode_imm(OP_BRZ, 0, -40),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_MEMORY, 0, 1);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[3] = {
            encode_imm(OP_LDI, 0, 1),
            encode_imm(OP_BRZ, 0, -40),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_halt(&vm, 2);
        check_reg(&vm, 0, 1);
            k3_vm_destroy(&vm);
    }

    {
        /* The 17-trit displacement range still has to stay inside memory. */
        bt_word program[3] = {
            encode_imm(OP_LDI, 0, 0),
            encode_imm(OP_BRZ, 0, K3_ISA_IMM_MAX),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_MEMORY, 0, 1);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[5] = {
            encode_imm(OP_LI, 0, 0),
            make_word(3),
            encode_a(OP_JMP, 0),
            encode_imm(OP_LDI, 1, 9),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 5);
        run_to_stop(&vm);
        check_halt(&vm, 4);
        check_reg(&vm, 0, 3);
        check_reg(&vm, 1, 9);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 4);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[4] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_VM_MEMORY_WORDS),
            encode_a(OP_JMP, 0),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_MEMORY, 0, 2);
        check_reg(&vm, 0, K3_VM_MEMORY_WORDS);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }
}

static void test_overflow_traps(void)
{
    {
        bt_word program[6] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MAX),
            encode_imm(OP_LDI, 1, 1),
            encode_imm(OP_LDI, 2, 7),
            encode_r3(OP_ADD, 2, 0, 1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 6);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 4);
        check_reg(&vm, 2, 7);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 4);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[3] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MAX),
            encode_imm(OP_ADDI, 0, 1)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 2);
        check_reg(&vm, 0, K3_WORD_MAX);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[5] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MIN),
            encode_imm(OP_LDI, 1, 1),
            encode_r3(OP_SUB, 2, 0, 1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 5);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 3);
        check_reg(&vm, 2, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 3);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[3] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MIN),
            encode_imm(OP_SUBI, 0, 1)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 2);
        check_reg(&vm, 0, K3_WORD_MIN);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[7] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MAX),
            encode_imm(OP_LDI, 1, 2),
            encode_imm(OP_LDI, 2, 7),
            encode_r3(OP_MUL, 2, 0, 1),
            encode_none(OP_NOP),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 7);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 4);
        check_reg(&vm, 2, 7);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 4);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[5] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MAX),
            encode_imm(OP_LDI, 1, 1),
            encode_r3(OP_SHL, 2, 0, 1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 5);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 3);
        check_reg(&vm, 2, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 3);
            k3_vm_destroy(&vm);
    }
}

static void test_shift_and_illegal_traps(void)
{
    {
        bt_word program[4] = {
            encode_imm(OP_LDI, 0, 5),
            encode_imm(OP_LDI, 1, K3_TRITS),
            encode_r3(OP_SHL, 2, 0, 1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_SHIFT, 0, 2);
        check_reg(&vm, 2, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 3);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[4] = {
            encode_imm(OP_LDI, 0, 5),
            encode_imm(OP_LDI, 1, -1),
            encode_r3(OP_SHR, 2, 0, 1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 4);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_SHIFT, 0, 2);
        check_reg(&vm, 2, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 3);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[3] = {
            encode_imm(OP_LDI, 0, 5),
            encode_imm(OP_SHLI, 0, K3_TRITS),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_SHIFT, 0, 1);
        check_reg(&vm, 0, 5);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[3] = {
            encode_imm(OP_LDI, 0, 5),
            encode_imm(OP_SHRI, 0, -1),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_SHIFT, 0, 1);
        check_reg(&vm, 0, 5);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[3] = {
            encode_imm(OP_LI, 0, 0),
            make_word(K3_WORD_MAX),
            encode_imm(OP_SHLI, 0, 1)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 3);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_OVERFLOW, 0, 2);
        check_reg(&vm, 0, K3_WORD_MAX);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 2);
            k3_vm_destroy(&vm);
    }

    /* Privileged instructions in user mode trap with ILLEGAL. */
    for (unsigned opcode = 25; opcode <= 26; ++opcode) {
        bt_word program[2] = {
            encode_none(opcode),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 2);
        k3_vm_set_mode(&vm, K3_MODE_USER);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_ILLEGAL, 0, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
        CHECK_EQ_I64(k3_vm_pc(&vm), 1);
        CHECK_EQ_I64(k3_vm_last_pc(&vm), 0);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[2] = {
            encode_r3(OP_ADD, 0, 0, 8),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 2);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_ILLEGAL, 0, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
            k3_vm_destroy(&vm);
    }

    {
        bt_word mov = encode_r2(OP_MOV, 1, 2);

        set_base3(&mov.t[8], 2, 8); /* unused C field is still allowed */

        bt_word program[2] = { mov, encode_none(OP_HALT) };
        bt_word five = make_word(5);
        k3_vm vm = {0};

        load_program(&vm, program, 2);
        check_reg(&vm, 2, 0);
        CHECK(k3_vm_set_reg(&vm, 2, &five));
        run_to_stop(&vm);
        check_halt(&vm, 1);
        check_reg(&vm, 1, 5);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[2] = {
            encode_imm_none(OP_TRAP, 7),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 2);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_EXPLICIT, 7, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
            k3_vm_destroy(&vm);
    }

    {
        bt_word program[2] = {
            encode_imm_none(OP_TRAP, K3_ISA_IMM_MIN),
            encode_none(OP_HALT)
        };
        k3_vm vm = {0};

        load_program(&vm, program, 2);
        run_to_stop(&vm);
        check_trap(&vm, K3_TRAP_EXPLICIT, K3_ISA_IMM_MIN, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
            k3_vm_destroy(&vm);
    }
}

static void test_fetch_faults(void)
{
    {
        k3_vm vm = {0};
        bt_word halt = encode_none(OP_HALT);

        k3_vm_destroy(&vm);
        k3_vm_init(&vm, NULL);
        CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD, &halt));
        CHECK(k3_vm_set_pc(&vm, K3_BOOT_LAST_WORD));

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_HALTED);
        check_halt(&vm, K3_BOOT_LAST_WORD);
        CHECK_EQ_I64(k3_vm_pc(&vm), K3_VM_MEMORY_WORDS);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_HALTED);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
            k3_vm_destroy(&vm);
    }

    {
        k3_vm vm = {0};
        bt_word li = encode_imm(OP_LI, 0, 0);
        bt_word literal = make_word(42);

        k3_vm_destroy(&vm);
        k3_vm_init(&vm, NULL);
        CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD - 1, &li));
        CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD, &literal));
        CHECK(k3_vm_set_pc(&vm, K3_BOOT_LAST_WORD - 1));

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_RUNNING);
        check_reg(&vm, 0, 42);
        CHECK_EQ_I64(k3_vm_pc(&vm), K3_VM_MEMORY_WORDS);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
        check_trap(&vm, K3_TRAP_MEMORY, 0, K3_VM_MEMORY_WORDS);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
        CHECK_EQ_I64(k3_vm_last_pc(&vm), K3_BOOT_LAST_WORD - 1);
            k3_vm_destroy(&vm);
    }

    {
        k3_vm vm = {0};
        bt_word nop = encode_none(OP_NOP);

        k3_vm_destroy(&vm);
        k3_vm_init(&vm, NULL);
        CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD, &nop));
        CHECK(k3_vm_set_pc(&vm, K3_BOOT_LAST_WORD));

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_RUNNING);
        CHECK_EQ_I64(k3_vm_pc(&vm), K3_VM_MEMORY_WORDS);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
        CHECK_EQ_I64(k3_vm_last_pc(&vm), K3_BOOT_LAST_WORD);

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
        check_trap(&vm, K3_TRAP_MEMORY, 0, K3_VM_MEMORY_WORDS);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
        CHECK_EQ_I64(k3_vm_last_pc(&vm), K3_BOOT_LAST_WORD);
        CHECK_EQ_I64(k3_vm_pc(&vm), K3_VM_MEMORY_WORDS);
            k3_vm_destroy(&vm);
    }

    {
        k3_vm vm = {0};
        bt_word li = encode_imm(OP_LI, 0, 0);
        bt_word value = make_word(42);

        k3_vm_destroy(&vm);
        k3_vm_init(&vm, NULL);
        CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD, &li));
        CHECK(k3_vm_set_reg(&vm, 0, &value));
        CHECK(k3_vm_set_pc(&vm, K3_BOOT_LAST_WORD));

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
        check_trap(&vm, K3_TRAP_MEMORY, 0, K3_BOOT_LAST_WORD);
        check_reg(&vm, 0, 42);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
        CHECK_EQ_I64(k3_vm_pc(&vm), K3_VM_MEMORY_WORDS);
            k3_vm_destroy(&vm);
    }

    {
        k3_vm vm = {0};

        k3_vm_destroy(&vm);
        k3_vm_init(&vm, NULL);
        bt_word invalid = make_word(0);
        invalid.t[0] = 2;
        CHECK(!k3_vm_set_mem(&vm, 0, &invalid));
        bt_word illegal = encode_none(80);
        CHECK(k3_vm_set_mem(&vm, 0, &illegal));

        CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
        check_trap(&vm, K3_TRAP_ILLEGAL, 0, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 1);
            k3_vm_destroy(&vm);
    }
}

typedef struct callback_state {
    unsigned steps;
    unsigned stops;
    unsigned last_event; /* 0 = none, 1 = step, 2 = stop */
    k3_vm_status last_status;
    k3_trap_reason last_reason;
    k3_addr last_stop_pc;
    uint64_t last_count;
} callback_state;

static void record_step(void *user, const k3_vm *vm)
{
    callback_state *state = user;

    ++state->steps;
    state->last_event = 1;
    state->last_status = k3_vm_get_status(vm);
    state->last_count = k3_vm_instruction_count(vm);
}

static void record_stop(void *user, const k3_vm *vm)
{
    callback_state *state = user;

    ++state->stops;
    state->last_event = 2;
    state->last_status = k3_vm_get_status(vm);
    state->last_reason = k3_vm_trap_reason(vm);
    state->last_stop_pc = k3_vm_stop_pc(vm);
    state->last_count = k3_vm_instruction_count(vm);
}

static void test_run_and_callbacks(void)
{
    bt_word program[3] = {
        encode_none(OP_NOP),
        encode_none(OP_NOP),
        encode_none(OP_HALT)
    };
    callback_state state = { 0 };
    k3_vm_callbacks callbacks = {
        &state, record_step, record_stop, NULL, NULL, NULL
    };
    k3_vm vm = {0};
    uint64_t executed = 99;

    k3_vm_destroy(&vm);
    k3_vm_init(&vm, &callbacks);
    CHECK(k3_vm_load(&vm, program, 3, 0));

    CHECK_EQ_I64(k3_vm_run(&vm, 0, &executed), K3_VM_RUNNING);
    CHECK_EQ_I64(executed, 0);
    CHECK_EQ_I64(state.steps, 0);
    CHECK_EQ_I64(state.stops, 0);
    CHECK_EQ_I64(state.last_event, 0);

    CHECK_EQ_I64(k3_vm_run(&vm, 1, &executed), K3_VM_RUNNING);
    CHECK_EQ_I64(executed, 1);
    CHECK_EQ_I64(k3_vm_pc(&vm), 1);
    CHECK_EQ_I64(state.steps, 1);
    CHECK_EQ_I64(state.stops, 0);
    CHECK_EQ_I64(state.last_event, 1);

    CHECK_EQ_I64(k3_vm_run(&vm, 1, &executed), K3_VM_RUNNING);
    CHECK_EQ_I64(executed, 1);
    CHECK_EQ_I64(k3_vm_pc(&vm), 2);
    CHECK_EQ_I64(state.steps, 2);
    CHECK_EQ_I64(state.stops, 0);
    CHECK_EQ_I64(state.last_event, 1);

    CHECK_EQ_I64(k3_vm_run(&vm, 10, &executed), K3_VM_HALTED);
    CHECK_EQ_I64(executed, 1);
    CHECK_EQ_I64(k3_vm_pc(&vm), 3);
    CHECK_EQ_I64(state.steps, 3);
    CHECK_EQ_I64(state.stops, 1);
    CHECK_EQ_I64(state.last_event, 2);
    CHECK_EQ_I64(state.last_status, K3_VM_HALTED);
    CHECK_EQ_I64(state.last_reason, K3_TRAP_NONE);
    CHECK_EQ_I64(state.last_stop_pc, 2);
    CHECK_EQ_I64(state.last_count, 3);

    CHECK_EQ_I64(k3_vm_run(&vm, 10, &executed), K3_VM_HALTED);
    CHECK_EQ_I64(executed, 0);
    CHECK_EQ_I64(state.steps, 3);
    CHECK_EQ_I64(state.stops, 1);
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_HALTED);
    CHECK_EQ_I64(state.steps, 3);
    CHECK_EQ_I64(state.stops, 1);

    k3_vm_reset(&vm);
    CHECK_EQ_I64(k3_vm_get_status(&vm), K3_VM_RUNNING);
    CHECK_EQ_I64(k3_vm_pc(&vm), 0);
    CHECK_EQ_I64(k3_vm_instruction_count(&vm), 0);
    CHECK(vm.callbacks.on_step == record_step);
    CHECK(vm.callbacks.on_stop == record_stop);
    check_mem(&vm, 2, word_i64(&program[2]));

    CHECK_EQ_I64(k3_vm_run(&vm, 10, &executed), K3_VM_HALTED);
    CHECK_EQ_I64(executed, 3);
    CHECK_EQ_I64(state.steps, 6);
    CHECK_EQ_I64(state.stops, 2);
    CHECK_EQ_I64(state.last_event, 2);
    CHECK_EQ_I64(state.last_count, 3);

    state = (callback_state){ 0 };
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, &callbacks);
    bt_word nop = encode_none(OP_NOP);
    CHECK(k3_vm_set_mem(&vm, K3_BOOT_LAST_WORD, &nop));
    CHECK(k3_vm_set_pc(&vm, K3_BOOT_LAST_WORD));

    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_RUNNING);
    CHECK_EQ_I64(state.steps, 1);
    CHECK_EQ_I64(state.stops, 0);
    CHECK_EQ_I64(state.last_event, 1);
    CHECK_EQ_I64(state.last_status, K3_VM_RUNNING);
    CHECK_EQ_I64(state.last_count, 1);

    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
    CHECK_EQ_I64(state.steps, 1);
    CHECK_EQ_I64(state.stops, 1);
    CHECK_EQ_I64(state.last_event, 2);
    CHECK_EQ_I64(state.last_status, K3_VM_TRAPPED);
    CHECK_EQ_I64(state.last_reason, K3_TRAP_MEMORY);
    CHECK_EQ_I64(state.last_stop_pc, K3_VM_MEMORY_WORDS);
    CHECK_EQ_I64(state.last_count, 1);

    k3_vm_set_callbacks(&vm, NULL);
    CHECK(vm.callbacks.user == NULL);
    CHECK(vm.callbacks.on_step == NULL);
    CHECK(vm.callbacks.on_stop == NULL);
    k3_vm_reset(&vm);
    CHECK(k3_vm_set_mem(&vm, 0, &nop));
    CHECK_EQ_I64(k3_vm_run(&vm, 1, &executed), K3_VM_RUNNING);
    CHECK_EQ_I64(state.steps, 1);
    CHECK_EQ_I64(state.stops, 1);

    {
        bt_word loop[2] = {
            encode_imm(OP_LDI, 0, 0),
            encode_a(OP_JMP, 0)
        };

        k3_vm_destroy(&vm);
        k3_vm_init(&vm, NULL);
        CHECK(k3_vm_load(&vm, loop, 2, 0));
        CHECK_EQ_I64(k3_vm_run(&vm, 5, &executed), K3_VM_RUNNING);
        CHECK_EQ_I64(executed, 5);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 5);
        CHECK_EQ_I64(k3_vm_pc(&vm), 1);
        CHECK_EQ_I64(k3_vm_run(&vm, 0, &executed), K3_VM_RUNNING);
        CHECK_EQ_I64(executed, 0);
        CHECK_EQ_I64(k3_vm_instruction_count(&vm), 5);
    }
    k3_vm_destroy(&vm);
}

static void test_kernel_trap_vector_and_eret(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);

    /*
     * Memory layout:
     * 0: LI r0, #50
     * 2: SETVEC r0
     * 3: LDI r1, #10
     * 4: TRAP #7
     * 5: HALT
     *
     * 50 (Kernel Trap Handler):
     * 50: ADDI r1, #20
     * 51: ERET
     */
    bt_word prog[] = {
        encode_imm(OP_LI, 0, 0),
        make_word(50),
        encode_a(OP_SETVEC, 0),
        encode_imm(OP_LDI, 1, 10),
        encode_imm_none(OP_TRAP, 7),
        encode_none(OP_HALT)
    };

    bt_word kernel[] = {
        encode_imm(OP_ADDI, 1, 20),
        encode_none(OP_ERET)
    };

    CHECK(k3_vm_load(&vm, prog, 6, 0));
    CHECK(k3_vm_load(&vm, kernel, 2, 50));

    uint64_t executed = 0;
    CHECK_EQ_I64(k3_vm_run(&vm, 100, &executed), K3_VM_HALTED);
    check_halt(&vm, 5);
    check_reg(&vm, 1, 30);
    CHECK_EQ_I64(vm.trap_vector, 50);
    k3_vm_destroy(&vm);
}

static bool audit_halt_syscall(void *user, k3_vm *vm, int32_t code)
{
    (void)user;
    (void)code;
    vm->status = K3_VM_HALTED;
    return true;
}

static void test_audit_regressions(void)
{
    k3_vm vm = {0};
    bt_word trap = encode_imm_none(OP_TRAP, 7);
    bt_word eret = encode_none(OP_ERET);
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    CHECK(k3_vm_set_mem(&vm, 0, &eret));
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
    CHECK_EQ_I64(vm.trap_reason, K3_TRAP_ILLEGAL);

    /* A second synchronous fault stops without overwriting the first frame. */
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    CHECK(k3_vm_set_mem(&vm, 0, &trap));
    CHECK(k3_vm_set_mem(&vm, 50, &trap));
    k3_vm_set_trap_vector(&vm, 50);
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_RUNNING);
    CHECK(vm.trap_context_valid && !vm.irq_enabled);
    CHECK_EQ_I64(vm.saved_pc, 1);
    k3_vm_raise_irq(&vm, 2);
    k3_vm_enable_irq(&vm, true); /* Even an explicit unmask cannot nest. */
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
    CHECK_EQ_I64(vm.saved_pc, 1);
    CHECK_EQ_I64(vm.saved_mode, K3_MODE_USER);
    CHECK_EQ_I64(vm.irq_pending, 4);

    /* ERET restores a previously masked interrupt state. */
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    CHECK(k3_vm_set_mem(&vm, 0, &trap));
    CHECK(k3_vm_set_mem(&vm, 50, &eret));
    k3_vm_set_trap_vector(&vm, 50);
    k3_vm_enable_irq(&vm, false);
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_RUNNING);
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_RUNNING);
    CHECK(!vm.trap_context_valid && !vm.irq_enabled);
    CHECK_EQ_I64(vm.pc, 1);

    /* Callback stops propagate to step callers and the stop observer. */
    callback_state events = {0};
    k3_vm_callbacks callbacks = {
        .user = &events, .on_step = record_step, .on_stop = record_stop,
        .on_syscall = audit_halt_syscall
    };
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, &callbacks);
    CHECK(k3_vm_set_mem(&vm, 0, &trap));
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_HALTED);
    CHECK_EQ_I64(events.steps, 1);
    CHECK_EQ_I64(events.stops, 1);
    CHECK_EQ_I64(events.last_event, 2);

    /* The literal half of LI must obey the same user bounds as fetch. */
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    bt_word li = encode_a(OP_LI, 0);
    CHECK(k3_vm_set_mem(&vm, 10, &li));
    CHECK(k3_vm_set_pc(&vm, 10));
    k3_vm_set_user_bounds(&vm, 10, 10);
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
    CHECK_EQ_I64(vm.trap_reason, K3_TRAP_MEMORY);

    /* Word and tryte accesses share the base array even with an extension. */
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    CHECK(k3_vm_map_page(&vm, 0, (65536 / K3_PAGE_WORDS) * K3_PAGE_WORDS,
        (65536 / K3_PAGE_WORDS) * K3_PAGE_WORDS, K3_MEM_RWX | K3_MEM_USER));
    bt_word value = make_word(123);
    bt_word got;
    tryte_t t = 0;
    CHECK(k3_vm_set_mem(&vm, 100, &value));
    CHECK(k3_vm_get_tryte(&vm, 300, &t));
    CHECK_EQ_I64(t, 123);
    CHECK(k3_vm_set_tryte(&vm, 300, 456));
    CHECK(k3_vm_get_mem(&vm, 100, &got));
    CHECK_EQ_I64(word_i64(&got), 456);
    CHECK(!k3_vm_get_tryte(&vm, UINT64_MAX, &t));
    /* Word 65536 must not wrap to user word zero during protection checks. */
    bt_word ldt = encode_r2(OP_LDT, 0, 1);
    CHECK(k3_vm_set_mem(&vm, 0, &ldt));
    value = make_word(65536 * 3);
    CHECK(k3_vm_set_reg(&vm, 1, &value));
    k3_vm_set_user_bounds(&vm, 0, 100);
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK_EQ_I64(k3_vm_step(&vm), K3_VM_TRAPPED);
    CHECK_EQ_I64(vm.trap_reason, K3_TRAP_MEMORY);
    k3_vm_set_mode(&vm, K3_MODE_KERNEL);
    CHECK(k3_vm_unmap_page(&vm, 0, (65536 / K3_PAGE_WORDS) * K3_PAGE_WORDS));
    k3_vm_destroy(&vm);
}

/* Compare the batched interpreter to individual reference steps. Keep the
 * guest code identical, including instruction timer and trap handlers. */
static void compare_run(k3_vm *fast, k3_vm *reference, uint64_t budget)
{
    uint64_t before = reference->instruction_count, count = 0;
    while (reference->instruction_count - before < budget &&
           reference->status == K3_VM_RUNNING)
        k3_vm_step(reference);
    CHECK_EQ_I64(k3_vm_run(fast, budget, &count), reference->status);
    CHECK_EQ_I64(count, reference->instruction_count - before);
    CHECK_EQ_I64(fast->instruction_count, reference->instruction_count);
    CHECK_EQ_I64(fast->pc, reference->pc);
    CHECK_EQ_I64(fast->last_pc, reference->last_pc);
    CHECK_EQ_I64(fast->stop_pc, reference->stop_pc);
    CHECK_EQ_I64(fast->trap_reason, reference->trap_reason);
    CHECK_EQ_I64(fast->trap_code, reference->trap_code);
    CHECK_EQ_I64(fast->mode, reference->mode);
    CHECK_EQ_I64(fast->asid, reference->asid);
    CHECK_EQ_I64(fast->trap_context_valid, reference->trap_context_valid);
    CHECK_EQ_I64(fast->saved_pc, reference->saved_pc);
    CHECK_EQ_I64(fast->saved_asid, reference->saved_asid);
    CHECK_EQ_I64(fast->saved_mode, reference->saved_mode);
    CHECK_EQ_I64(fast->irq_enabled, reference->irq_enabled);
    CHECK_EQ_I64(fast->active_irq, reference->active_irq);
    CHECK_EQ_I64(fast->irq_pending, reference->irq_pending);
    CHECK_EQ_I64(fast->timer.remaining, reference->timer.remaining);
    CHECK_EQ_I64(fast->fault.cause, reference->fault.cause);
    CHECK_EQ_I64(fast->fault.address, reference->fault.address);
    CHECK_EQ_I64(fast->fault.access, reference->fault.access);
    CHECK_EQ_I64(fast->fault.physical, reference->fault.physical);
    for (unsigned i = 0; i < K3_VM_REGISTER_COUNT; ++i)
        CHECK(!memcmp(fast->regs[i].t, reference->regs[i].t, K3_TRITS));
}

static bool remap_on_read(void *user, k3_vm *vm, k3_addr address, bt_word *out)
{
    int *calls = user;
    ++*calls;
    CHECK_EQ_I64(address, 2200);
    CHECK_EQ_I64(vm->instruction_count, 4);
    CHECK_EQ_I64(vm->timer.remaining, 12);
    check_reg(vm, 1, 42);
    *out = make_word(17);
    /* Reclaim a frame used by the previous LOAD while in the device.
     * The next LOAD must retranslate and the STORE must check W. */
    return k3_memory_remap(&vm->memory, 0, 729, 1458, K3_MEM_R);
}

static void test_batched_execution(void)
{
    k3_vm fast = {0}, ref = {0};
    k3_vm *both[] = {&fast, &ref};
    bt_word program[] = {
        encode_imm(OP_LDI, 0, -9401), encode_imm(OP_LDI, 1, 1),
        encode_imm(OP_LDI, 2, -1), encode_imm(OP_LDI, 3, 26),
        encode_r2(OP_STORE, 0, 2), encode_r2(OP_LOAD, 4, 2),
        encode_r3(OP_SHR, 4, 4, 3), encode_r3(OP_SHL, 4, 4, 3),
        encode_r3(OP_CMP, 5, 0, 4), encode_r2(OP_NEG, 5, 5),
        encode_r3(OP_MUL, 4, 5, 0), encode_r3(OP_ADD, 0, 0, 1),
        encode_imm(OP_SUBI, 3, 1), encode_imm(OP_BRN, 3, -11),
        encode_imm(OP_BRNZ, 1, -11),
    };
    /* User code and stack switch through ASID zero on periodic interrupts.
     * The last word is reached with the signed T27 pointer -1. */
    for (int i = 0; i < 2; ++i) {
        k3_vm *vm = both[i];
        k3_vm_init(vm, NULL);
        bt_word handler[] = { encode_imm(OP_ADDI, 6, 1), encode_none(OP_ERET) };
        CHECK(k3_vm_load(vm, handler, 2, 0));
        k3_vm_set_trap_vector(vm, 0);
        vm->control.kernel_stack = 2916;
        vm->control.stack_switch = true;
        CHECK(k3_vm_create_space(vm, 7));
        CHECK(k3_vm_map_page(vm, 7, 0, 729, K3_MEM_RWX | K3_MEM_USER));
        CHECK(k3_vm_map_page(vm, 7, K3_ADDRESS_SPACE_WORDS - K3_PAGE_WORDS,
                             1458, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
        CHECK(k3_vm_switch_space(vm, 7));
        CHECK(k3_vm_load(vm, program, sizeof(program) / sizeof(*program), 0));
        vm->regs[7] = make_word(K3_WORD_MIN);
        vm->timer = (k3_instruction_timer){.enabled = true, .interval = 37, .remaining = 0};
        k3_vm_set_mode(vm, K3_MODE_USER);
    }
    for (unsigned n = 0; n < 43; n++) {
        compare_run(&fast, &ref, 1024 + 13 * n);
        bt_word a, b;
        CHECK(k3_memory_read_physical(&fast.memory, 2186, &a));
        CHECK(k3_memory_read_physical(&ref.memory, 2186, &b));
        CHECK(!memcmp(a.t, b.t, K3_TRITS));
    }
    CHECK(word_i64(&fast.regs[6]) > 0);
    CHECK_EQ_I64(fast.status, K3_VM_RUNNING);
    k3_vm_destroy(&fast);
    k3_vm_destroy(&ref);

    /* Re-enter code after rewriting both its opcode and LI literal through
     * a different virtual mapping of the same physical page. */
    bt_word alias[] = {
        encode_imm(OP_LDI, 0, 0), encode_a(OP_LI, 1), make_word(K3_WORD_MIN),
        encode_imm(OP_BRNZ, 0, 7), encode_a(OP_LI, 2), encode_imm(OP_LDI, 0, 1),
        encode_imm(OP_LDI, 3, 729), encode_r2(OP_STORE, 2, 3),
        encode_imm(OP_ADDI, 3, 2), encode_r2(OP_STORE, 4, 3),
        encode_imm(OP_BRNZ, 3, -11), encode_none(OP_HALT)
    };
    for (int i = 0; i < 2; ++i) {
        k3_vm *vm = both[i];
        load_program(vm, alias, sizeof(alias) / sizeof(*alias));
        CHECK(k3_vm_unmap_page(vm, 0, 729));
        CHECK(k3_vm_map_page(vm, 0, 729, 0, K3_MEM_R | K3_MEM_W));
        vm->regs[4] = make_word(K3_WORD_MAX);
    }
    compare_run(&fast, &ref, 1000);
    CHECK_EQ_I64(fast.status, K3_VM_HALTED);
    check_reg(&fast, 1, K3_WORD_MAX);

    /* The branch itself faults if the target crosses into a page with
     * no execute permission. */
    bt_word boundary[] = { encode_imm(OP_LDI, 0, 1), encode_imm(OP_BRNZ, 0, 727) };
    for (int i = 0; i < 2; ++i) {
        load_program(both[i], boundary, 2);
        CHECK(k3_vm_protect_page(both[i], 0, 729, K3_MEM_R));
    }
    compare_run(&fast, &ref, 1000);
    CHECK_EQ_I64(fast.fault.cause, K3_FAULT_PERMISSION);
    CHECK_EQ_I64(fast.stop_pc, 1);

    /* A user window ending inside a page still checks each access. */
    bt_word clipped[] = { encode_imm(OP_LDI, 0, 731), encode_r2(OP_LOAD, 1, 0),
                          encode_imm(OP_ADDI, 0, 1), encode_r2(OP_LOAD, 1, 0) };
    for (int i = 0; i < 2; ++i) {
        load_program(both[i], clipped, 4);
        bt_word v = make_word(-4321);
        CHECK(k3_vm_set_mem(both[i], 731, &v));
        k3_vm_set_user_bounds(both[i], 0, 731);
        k3_vm_set_mode(both[i], K3_MODE_USER);
    }
    compare_run(&fast, &ref, 1000);
    CHECK_EQ_I64(fast.fault.address, 732);
    check_reg(&fast, 1, -4321);

    int calls[2] = {0};
    bt_word mmio[] = {
        encode_imm(OP_LDI, 0, 729), encode_r2(OP_LOAD, 1, 0),
        encode_imm(OP_LDI, 2, 2200), encode_r2(OP_LOAD, 3, 2),
        encode_r2(OP_LOAD, 4, 0), encode_r2(OP_STORE, 3, 0)
    };
    for (int i = 0; i < 2; ++i) {
        k3_vm *vm = both[i];
        load_program(vm, mmio, 6);
        k3_vm_callbacks cb = {.user = &calls[i], .on_mmio_read = remap_on_read};
        k3_vm_set_callbacks(vm, &cb);
        bt_word v = make_word(42);
        CHECK(k3_vm_set_mem(vm, 729, &v));
        v = make_word(-42);
        CHECK(k3_vm_set_mem(vm, 1458, &v));
        CHECK(k3_vm_set_mem(vm, 2187, &v));
        CHECK(k3_vm_add_device(vm, 2200, 1, K3_MEM_R));
        vm->timer = (k3_instruction_timer){.enabled = true, .interval = 15, .remaining = 15};
    }
    compare_run(&fast, &ref, 1000);
    CHECK_EQ_I64(calls[0], 1);
    CHECK_EQ_I64(calls[1], 1);
    CHECK_EQ_I64(fast.fault.cause, K3_FAULT_PERMISSION);
    CHECK_EQ_I64(fast.fault.access, K3_MEM_W);
    check_reg(&fast, 3, 17);
    check_reg(&fast, 4, -42);

    /* An interrupted terminal executes nothing. A failed fetch consumes
     * one terminal attempt but neither an instruction nor a timer tick. */
    load_program(&fast, program, sizeof(program) / sizeof(*program));
    k3_vm_set_trap_vector(&fast, 0);
    fast.pc = K3_ADDRESS_SPACE_WORDS;
    fast.timer = (k3_instruction_timer){.enabled = true, .interval = 8, .remaining = 8};
    volatile sig_atomic_t stop = 1;
    uint64_t count;
    CHECK_EQ_I64(k3_vm_run_terminal(&fast, 1000, &count, &stop), K3_VM_RUNNING);
    CHECK_EQ_I64(count, 0);
    CHECK_EQ_I64(fast.pc, K3_ADDRESS_SPACE_WORDS);
    stop = 0;
    CHECK_EQ_I64(k3_vm_run_terminal(&fast, 1, &count, &stop), K3_VM_RUNNING);
    CHECK_EQ_I64(count, 0);
    CHECK_EQ_I64(fast.pc, 0);
    CHECK_EQ_I64(fast.timer.remaining, 8);
    k3_vm_destroy(&fast);
    k3_vm_destroy(&ref);
}

int main(void)
{
    test_batched_execution();
    test_audit_regressions();
    test_encoding_examples();
    test_init_and_accessors();
    test_mov_ldi_neg_li();
    test_alu();
    test_shifts();
    test_memory();
    test_tryte_memory();
    test_control_flow();
    test_overflow_traps();
    test_shift_and_illegal_traps();
    test_fetch_faults();
    test_run_and_callbacks();
    test_kernel_trap_vector_and_eret();

    printf("test_vm: %lu checks, %lu failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

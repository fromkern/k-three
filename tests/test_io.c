#define _POSIX_C_SOURCE 200809L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>

#include "io.h"
#include "ternary.h"
#include "vm.h"

enum {
    OP_NOP = 0,
    OP_HALT = 1,
    OP_LOAD = 15,
    OP_STORE = 16,
    OP_LI = 23,
    OP_ERET = 25,
    OP_SETVEC = 26
};

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(expr) do { \
    g_checks++; \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
        g_failures++; \
    } \
} while (0)

#define CHECK_EQ_I64(a, b) do { \
    g_checks++; \
    int64_t _a = (int64_t)(a); \
    int64_t _b = (int64_t)(b); \
    if (_a != _b) { \
        fprintf(stderr, "%s:%d: check failed: %lld == %lld (%s == %s)\n", \
                __FILE__, __LINE__, (long long)_a, (long long)_b, #a, #b); \
        g_failures++; \
    } \
} while (0)

static int64_t helper_get_reg(const k3_vm *vm, uint8_t r)
{
    bt_word w;
    int64_t val = 0;
    k3_vm_get_reg(vm, r, &w);
    bt_word_to_i64(&w, &val);
    return val;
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

static bt_word encode_r2(unsigned opcode, unsigned a, unsigned b)
{
    bt_word w;
    bt_word_zero(&w);
    set_base3(w.t, 4, opcode);
    set_base3(&w.t[4], 2, a);
    set_base3(&w.t[6], 2, b);
    return w;
}

/* Encode: LI rd, #imm (2 words) */
static void encode_li(k3_vm *vm, k3_addr addr, uint8_t rd, int64_t imm)
{
    bt_word op;
    bt_word lit;
    bt_word_zero(&op);
    set_base3(op.t, 4, OP_LI);
    set_base3(&op.t[4], 2, rd);
    bt_word_from_i64(imm, &lit);
    k3_vm_set_mem(vm, addr, &op);
    k3_vm_set_mem(vm, addr + 1, &lit);
}

/* Encode: LOAD rd, [ra] */
static void encode_load(k3_vm *vm, k3_addr addr, uint8_t rd, uint8_t ra)
{
    bt_word op = encode_r2(OP_LOAD, rd, ra);
    k3_vm_set_mem(vm, addr, &op);
}

/* Encode: STORE rd, [ra] */
static void encode_store(k3_vm *vm, k3_addr addr, uint8_t rd, uint8_t ra)
{
    bt_word op = encode_r2(OP_STORE, rd, ra);
    k3_vm_set_mem(vm, addr, &op);
}

static void test_standard_mmio_read(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    k3_io_attach(&vm);

    bt_word halt_op = encode_none(OP_HALT);

    /* 1. Read MEMSIZE register at 5015 via LOAD */
    /* Code: LI r1, #5015; LOAD r0, [r1]; HALT */
    encode_li(&vm, 0, 1, K3_MMIO_SYS_MEMSIZE);
    encode_load(&vm, 2, 0, 1);
    k3_vm_set_mem(&vm, 3, &halt_op);

    uint64_t executed = 0;
    k3_vm_status status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), K3_VM_MEMORY_WORDS);

    /* 2. Read RNG_WORD register at 5008 */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    encode_li(&vm, 0, 1, K3_MMIO_RNG_WORD);
    encode_load(&vm, 2, 0, 1);
    k3_vm_set_mem(&vm, 3, &halt_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    int64_t rng1 = helper_get_reg(&vm, 0);
    CHECK(rng1 >= -K3_WORD_MAX && rng1 <= K3_WORD_MAX);

    /* 3. Read RNG_TRIT register at 5009 */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    encode_li(&vm, 0, 1, K3_MMIO_RNG_TRIT);
    encode_load(&vm, 2, 0, 1);
    k3_vm_set_mem(&vm, 3, &halt_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    int64_t trit = helper_get_reg(&vm, 0);
    CHECK(trit == -1 || trit == 0 || trit == 1);

    /* 4. Read TIMER_L register at 5004 */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    encode_li(&vm, 0, 1, K3_MMIO_TIMER_L);
    encode_load(&vm, 2, 0, 1);
    k3_vm_set_mem(&vm, 3, &halt_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    int64_t timer_val = helper_get_reg(&vm, 0);
    CHECK(timer_val >= -K3_WORD_MAX && timer_val <= K3_WORD_MAX);
    k3_vm_destroy(&vm);
}

static void test_standard_mmio_write(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    k3_io_attach(&vm);

    bt_word halt_op = encode_none(OP_HALT);

    /* 1. Write to SYS_LEDS register at 5012 */
    /* Code: LI r0, #42; LI r1, #5012; STORE r0, [r1]; HALT */
    encode_li(&vm, 0, 0, 42);
    encode_li(&vm, 2, 1, K3_MMIO_SYS_LEDS);
    encode_store(&vm, 4, 0, 1);
    k3_vm_set_mem(&vm, 5, &halt_op);

    uint64_t executed = 0;
    k3_vm_status status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(k3_io_get_leds(), 42);

    /* Now read SYS_LEDS back through MMIO LOAD */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    encode_li(&vm, 0, 1, K3_MMIO_SYS_LEDS);
    encode_load(&vm, 2, 0, 1);
    k3_vm_set_mem(&vm, 3, &halt_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), 42);

    /* 2. Write to SYS_HALT at 5011 halts the CPU */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    /* LI r0, #1; LI r1, #5011; STORE r0, [r1]; (no HALT insn follows) */
    encode_li(&vm, 0, 0, 1);
    encode_li(&vm, 2, 1, K3_MMIO_SYS_HALT);
    encode_store(&vm, 4, 0, 1);
    /* Next instruction would be NOP */
    bt_word nop_op = encode_none(OP_NOP);
    k3_vm_set_mem(&vm, 5, &nop_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    k3_vm_destroy(&vm);
}

/* Custom MMIO device test */
static int64_t s_custom_dev_reg = 0;

static bool custom_dev_read(void *user, k3_vm *vm, k3_addr addr, bt_word *out)
{
    (void)user;
    (void)vm;
    if (addr == 5100) {
        return bt_word_from_i64(s_custom_dev_reg * 2, out);
    }
    return false;
}

static bool custom_dev_write(void *user, k3_vm *vm, k3_addr addr, const bt_word *val)
{
    (void)user;
    (void)vm;
    if (addr == 5100) {
        int64_t v = 0;
        bt_word_to_i64(val, &v);
        s_custom_dev_reg = v;
        return true;
    }
    return false;
}

static void test_custom_device(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    CHECK(k3_io_register_device(5100, 1, custom_dev_read, custom_dev_write, NULL));
    k3_io_attach(&vm);

    bt_word halt_op = encode_none(OP_HALT);

    /* Write 15 to custom device at 5100 */
    encode_li(&vm, 0, 0, 15);
    encode_li(&vm, 2, 1, 5100);
    encode_store(&vm, 4, 0, 1);
    k3_vm_set_mem(&vm, 5, &halt_op);

    uint64_t executed = 0;
    k3_vm_status status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(s_custom_dev_reg, 15);

    /* Read back: custom device returns val * 2 = 30 */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    encode_li(&vm, 0, 1, 5100);
    encode_load(&vm, 2, 0, 1);
    k3_vm_set_mem(&vm, 3, &halt_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), 30);
    k3_vm_destroy(&vm);
}

/* Encode: SETVEC ra */
static void encode_setvec(k3_vm *vm, k3_addr addr, uint8_t ra)
{
    bt_word op;
    bt_word_zero(&op);
    set_base3(op.t, 4, OP_SETVEC);
    set_base3(&op.t[4], 2, ra);
    k3_vm_set_mem(vm, addr, &op);
}

/* Encode: ERET */
static void encode_eret(k3_vm *vm, k3_addr addr)
{
    bt_word op = encode_none(OP_ERET);
    k3_vm_set_mem(vm, addr, &op);
}

static void test_hardware_interrupts(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    k3_io_attach(&vm);

    /* Trap/Interrupt handler at address 30 */
    /* Code: LI r2, #888; ERET */
    encode_li(&vm, 30, 2, 888);
    encode_eret(&vm, 32);

    /* Main code at address 0 */
    /* Code:
     * 0: LI r0, #30
     * 2: SETVEC r0
     * 3: NOP
     * 4: HALT
     */
    encode_li(&vm, 0, 0, 30);
    encode_setvec(&vm, 2, 0);
    bt_word nop_op = encode_none(OP_NOP);
    k3_vm_set_mem(&vm, 3, &nop_op);
    bt_word halt_op = encode_none(OP_HALT);
    k3_vm_set_mem(&vm, 4, &halt_op);

    /* Test 1: Step to setvec */
    k3_vm_step(&vm); /* executes LI r0, #30 (pc -> 2) */
    k3_vm_step(&vm); /* executes SETVEC r0 (pc -> 3, trap_vector -> 30) */
    CHECK_EQ_I64(k3_vm_get_trap_vector(&vm), 30);

    /* Raise IRQ line 1 manually */
    k3_vm_raise_irq(&vm, 1);
    CHECK_EQ_I64(k3_vm_pending_irqs(&vm), 2); /* bit 1 */

    /* Next step vectors to 30 and executes LI r2, #888 at 30: pc -> 32, r2 -> 888 */
    k3_vm_step(&vm);
    CHECK_EQ_I64(vm.pc, 32);
    CHECK_EQ_I64(helper_get_reg(&vm, 2), 888);
    CHECK_EQ_I64(vm.saved_pc, 3); /* saved return address is NOP at 3 */
    CHECK_EQ_I64(vm.trap_reason, K3_TRAP_INTERRUPT);
    CHECK_EQ_I64(vm.trap_code, 1);
    CHECK_EQ_I64(vm.active_irq, 1);

    /* Next step executes ERET at 32: restores pc = 3, active_irq = -1 */
    k3_vm_step(&vm);
    CHECK_EQ_I64(vm.pc, 3);
    CHECK_EQ_I64(k3_vm_active_irq(&vm), -1);
    CHECK(k3_vm_irq_enabled(&vm));

    /* Next step executes NOP at 3 */
    k3_vm_step(&vm); /* NOP */
    CHECK_EQ_I64(vm.pc, 4);

    /* Next step executes HALT at 4 */
    k3_vm_step(&vm); /* HALT */
    CHECK_EQ_I64(vm.status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 2), 888);

    /* Test 2: Trigger IRQ via MMIO register write to IO_SYS_IRQ_CTRL */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    encode_li(&vm, 30, 2, 777);
    encode_eret(&vm, 32);

    /* Main code:
     * 0: LI r0, #30
     * 2: SETVEC r0
     * 3: LI r0, #(1 | (1 << 9))   ; enable IRQ and raise line 0 via MMIO
     * 5: LI r1, #5016             ; IO_SYS_IRQ_CTRL
     * 7: STORE r0, [r1]           ; triggers IRQ 0
     * 8: NOP
     * 9: HALT
     */
    encode_li(&vm, 0, 0, 30);
    encode_setvec(&vm, 2, 0);
    encode_li(&vm, 3, 0, (1 | (1 << 9)));
    encode_li(&vm, 5, 1, K3_MMIO_SYS_IRQ_CTRL);
    encode_store(&vm, 7, 0, 1);
    k3_vm_set_mem(&vm, 8, &nop_op);
    k3_vm_set_mem(&vm, 9, &halt_op);

    uint64_t executed = 0;
    k3_vm_status status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 2), 777);
    k3_vm_destroy(&vm);
}

static bool register_write(k3_vm *vm, k3_addr address, int64_t value)
{
    bt_word word;
    bt_word_set_value(&word, value);
    return k3_vm_write(vm, address, &word);
}

static int64_t register_read(k3_vm *vm, k3_addr address)
{
    bt_word word;
    CHECK(k3_vm_read(vm, address, K3_MEM_R, &word));
    return bt_word_value(&word);
}

struct net_fixture {
    int size;
    unsigned sent;
};

static bool collect_packet(void *user, const uint8_t *data, size_t n)
{
    struct net_fixture *fixture = user;
    CHECK(n == K3_NET_FRAME_MAX);
    CHECK(data[0] == 0 && data[255] == 255 && data[n-1] == (n-1) % 256);
    fixture->sent++;
    return fixture->sent == 1;
}

static int supply_packet(void *user, uint8_t *data, size_t capacity)
{
    struct net_fixture *fixture = user;
    int n = fixture->size;
    CHECK(capacity == K3_NET_FRAME_MAX);
    fixture->size = 0;
    for (int i = 0; i < n && (size_t)i < capacity; i++)
        data[i] = (uint8_t)(255 - i % 256);
    return n;
}

static int check_primitive(void *user, uint8_t *buf, size_t n, size_t capacity)
{
    CHECK(capacity == K3_CRYPTO_MAX + 1);
    CHECK(n == 2 && buf[0] == 4 && buf[1] == 255);
    int result = *(int *)user;
    buf[0] = 1;
    buf[1] = 128;
    return result;
}

static void test_crypto(void)
{
    k3_vm vm;
    bt_word out;
    int reply = 2;
    k3_io_init();
    k3_vm_init(&vm, NULL);
    k3_io_attach(&vm);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_CRYPTO_CAP), 0);
    CHECK(!register_write(&vm, K3_MMIO_CRYPTO_CMD, 1));
    k3_io_set_crypto(check_primitive, &reply);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_CRYPTO_CAP), 1);
    CHECK(!register_write(&vm, K3_MMIO_CRYPTO_DATA, -1));
    CHECK(!register_write(&vm, K3_MMIO_CRYPTO_DATA, 256));
    CHECK(!register_write(&vm, K3_MMIO_CRYPTO_CMD, 10));
    for (int i = 0; i < 3; i++) {
        CHECK(register_write(&vm, K3_MMIO_CRYPTO_DATA, 255));
        CHECK(register_write(&vm, K3_MMIO_CRYPTO_CMD, 4));
        CHECK(!register_write(&vm, K3_MMIO_CRYPTO_DATA, 255));
        CHECK_EQ_I64(register_read(&vm, K3_MMIO_CRYPTO_CMD), i ? -1 : 1);
        if (!i)
            CHECK_EQ_I64(register_read(&vm, K3_MMIO_CRYPTO_DATA), 128);
        CHECK(!k3_vm_read(&vm, K3_MMIO_CRYPTO_DATA, K3_MEM_R, &out));
        CHECK(register_write(&vm, K3_MMIO_CRYPTO_CMD, 0));
        reply = i ? -1 : K3_CRYPTO_MAX + 2;
    }
    vm.mode = K3_MODE_USER;
    CHECK(!k3_vm_read(&vm, K3_MMIO_CRYPTO_CAP, K3_MEM_R, &out));
    k3_vm_destroy(&vm);
    k3_io_init();
}

static void test_network(void)
{
    struct net_fixture fixture = {0};
    k3_vm vm;
    bt_word value;
    k3_io_init();
    k3_vm_init(&vm, NULL);
    k3_io_attach(&vm);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_LINK), 0);
    CHECK(!register_write(&vm, K3_MMIO_NET_TX_DATA, 0));
    CHECK(!k3_io_register_device(K3_MMIO_NET_RX_DATA, 1, custom_dev_read, custom_dev_write, NULL));
    k3_io_set_network(collect_packet, supply_packet, &fixture);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_LINK), 1);
    CHECK(!register_write(&vm, K3_MMIO_NET_TX_DATA, 256));
    CHECK(!register_write(&vm, K3_MMIO_NET_TX_DATA, -1));
    CHECK(!register_write(&vm, K3_MMIO_NET_TX, K3_WORD_MAX));
    CHECK(register_write(&vm, K3_MMIO_NET_TX_DATA, 1));
    CHECK(!register_write(&vm, K3_MMIO_NET_TX, 1));
    CHECK(register_write(&vm, K3_MMIO_NET_TX, 0));
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < K3_NET_FRAME_MAX; i++)
            CHECK(register_write(&vm, K3_MMIO_NET_TX_DATA, i % 256));
        CHECK(!register_write(&vm, K3_MMIO_NET_TX_DATA, 1));
        CHECK(!register_write(&vm, K3_MMIO_NET_TX, 14));
        CHECK(register_write(&vm, K3_MMIO_NET_TX, K3_NET_FRAME_MAX));
        CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_TX), pass ? -1 : 1);
    }
    CHECK(fixture.sent == 2);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX), 0);
    CHECK(!k3_vm_read(&vm, K3_MMIO_NET_RX_DATA, K3_MEM_R, &value));
    fixture.size = K3_NET_FRAME_MAX + 1;
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX), -1);
    fixture.size = 13;
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX), -1);
    fixture.size = K3_NET_FRAME_MAX;
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX), K3_NET_FRAME_MAX);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX_DATA), 255);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX), K3_NET_FRAME_MAX-1);
    CHECK(!register_write(&vm, K3_MMIO_NET_RX, 1));
    CHECK(register_write(&vm, K3_MMIO_NET_RX, 0));
    fixture.size = 14;
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX), 14);
    for (int i = 0; i < 14; i++)
        CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX_DATA), 255-i);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_RX), 0);
    CHECK(!k3_vm_read(&vm, K3_MMIO_NET_LINK, K3_MEM_X, &value));
    vm.mode = K3_MODE_USER;
    CHECK(!k3_vm_read(&vm, K3_MMIO_NET_LINK, K3_MEM_R, &value));
    CHECK(!register_write(&vm, K3_MMIO_NET_TX_DATA, 44));
    vm.mode = K3_MODE_KERNEL;
    k3_io_reset();
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_NET_LINK), 0);
    k3_vm_destroy(&vm);
}

static bool verify_frame(void *opaque, const uint8_t *pixels, size_t count)
{
    int *calls = opaque;
    CHECK(count == 324 * 216);
    CHECK(pixels[0] == 26 && pixels[1] == 0);
    CHECK(pixels[count - 1] == 13 && pixels[count - 2] == 13);
    CHECK(pixels[count - 3] == 0 && pixels[count - 325] == 13);
    return ++*calls == 1;
}

static bool verify_wide(void *opaque, const uint8_t *pixels, size_t count)
{
    int *calls = opaque;
    CHECK(count == 486 * 324);
    CHECK(pixels[count - 1] == 17 && pixels[count - 487] == 17);
    CHECK(pixels[count - 2] == 0 && pixels[0] == 0);
    ++*calls;
    return true;
}

static void test_framebuffer(void)
{
    k3_vm vm;
    bt_word value;
    int calls = 0;
    k3_io_init();
    k3_vm_init(&vm, NULL);
    k3_io_attach(&vm);
    CHECK(!k3_io_register_device(K3_MMIO_FB_PRESENT, 1, custom_dev_read, custom_dev_write, NULL));
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_WIDTH), 324);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_HEIGHT), 216);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_COLORS), 27);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_PRESENT), 0);
    CHECK(!register_write(&vm, K3_MMIO_FB_WIDTH, 3));
    CHECK(!register_write(&vm, K3_MMIO_FB_CURSOR, -1));
    CHECK(!register_write(&vm, K3_MMIO_FB_CURSOR, K3_WORD_MAX));
    CHECK(!register_write(&vm, K3_MMIO_FB_PIXEL, 27));
    CHECK(!register_write(&vm, K3_MMIO_FB_PIXEL, -1));
    CHECK(register_write(&vm, K3_MMIO_FB_PIXEL, 26));
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_CURSOR), 1);
    CHECK(!register_write(&vm, K3_MMIO_FB_FILL, 1));
    CHECK(register_write(&vm, K3_MMIO_FB_X, 322));
    CHECK(register_write(&vm, K3_MMIO_FB_Y, 214));
    CHECK(register_write(&vm, K3_MMIO_FB_W, 3));
    CHECK(register_write(&vm, K3_MMIO_FB_H, 2));
    CHECK(!register_write(&vm, K3_MMIO_FB_FILL, 12));
    CHECK(register_write(&vm, K3_MMIO_FB_W, 2));
    CHECK(!register_write(&vm, K3_MMIO_FB_FILL, K3_WORD_MAX));
    CHECK(register_write(&vm, K3_MMIO_FB_FILL, 13));
    CHECK(register_write(&vm, K3_MMIO_FB_CURSOR, K3_FB_PIXELS - 1));
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_PIXEL), 13);
    CHECK(!k3_vm_read(&vm, K3_MMIO_FB_PIXEL, K3_MEM_R, &value));
    CHECK(!register_write(&vm, K3_MMIO_FB_PIXEL, 4));
    CHECK(!k3_vm_read(&vm, K3_MMIO_FB_WIDTH, K3_MEM_X, &value));
    vm.mode = K3_MODE_USER;
    CHECK(!register_write(&vm, K3_MMIO_FB_PRESENT, 1));
    CHECK(!k3_vm_read(&vm, K3_MMIO_FB_WIDTH, K3_MEM_R, &value));
    vm.mode = K3_MODE_KERNEL;
    k3_io_set_frame_sink(verify_frame, &calls);
    CHECK(!register_write(&vm, K3_MMIO_FB_PRESENT, 2));
    CHECK(register_write(&vm, K3_MMIO_FB_PRESENT, 1));
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_PRESENT), 1);
    CHECK(register_write(&vm, K3_MMIO_FB_PRESENT, 1));
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_PRESENT), -1);
    CHECK_EQ_I64(calls, 2);
    k3_io_reset();
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_PIXEL), 0);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_PRESENT), 0);
    k3_io_set_wide_frame(true);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_WIDTH), 486);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_HEIGHT), 324);
    CHECK(register_write(&vm, K3_MMIO_FB_X, 485));
    CHECK(register_write(&vm, K3_MMIO_FB_Y, 322));
    CHECK(register_write(&vm, K3_MMIO_FB_W, 1));
    CHECK(register_write(&vm, K3_MMIO_FB_H, 3));
    CHECK(!register_write(&vm, K3_MMIO_FB_FILL, 17));
    CHECK(register_write(&vm, K3_MMIO_FB_H, 2));
    CHECK(register_write(&vm, K3_MMIO_FB_FILL, 17));
    k3_io_set_frame_sink(verify_wide, &calls);
    CHECK(register_write(&vm, K3_MMIO_FB_PRESENT, 1));
    CHECK_EQ_I64(calls, 3);
    k3_io_reset();
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_FB_WIDTH), 324);
    k3_vm_destroy(&vm);
}

static void test_instruction_timer(void)
{
    k3_vm vm, other;
    k3_vm_init(&vm, NULL);
    k3_vm_init(&other, NULL);
    k3_io_init();
    k3_io_attach(&vm);
    k3_io_attach(&other);
    bt_word nop = encode_none(OP_NOP);
    for (k3_addr pc = 0; pc < 32; ++pc) CHECK(k3_vm_set_mem(&vm, pc, &nop));
    encode_eret(&vm, 31);
    k3_vm_set_trap_vector(&vm, 30);
    CHECK(!register_write(&vm, K3_MMIO_TIMER_CTRL, 1));
    CHECK(!vm.timer.enabled && vm.timer.interval == 0);
    CHECK(register_write(&vm, K3_MMIO_TIMER_INT, 3));
    CHECK(register_write(&vm, K3_MMIO_TIMER_CTRL, 1));
    CHECK(register_read(&vm, K3_MMIO_TIMER_INT) == 3);
    CHECK(register_read(&other, K3_MMIO_TIMER_INT) == 0);
    CHECK(!other.timer.enabled);
    for (int i = 0; i < 2; ++i) {
        CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
        CHECK(vm.irq_pending == 0 && !vm.trap_context_valid);
    }
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.pc == 3 && vm.irq_pending == 1);
    CHECK(register_read(&vm, K3_MMIO_TIMER_CTRL) == 9);
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.pc == 31 && vm.active_irq == 0 && vm.saved_pc == 3);
    CHECK(vm.trap_reason == K3_TRAP_INTERRUPT && vm.trap_code == 0);
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.pc == 3 && !vm.trap_context_valid && vm.irq_enabled);
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.pc == 4 && vm.irq_pending == 1);
    k3_vm_enable_irq(&vm, false);
    CHECK(k3_vm_run(&vm, 10, NULL) == K3_VM_RUNNING);
    CHECK(vm.pc == 14 && vm.irq_pending == 1 && !vm.trap_context_valid);
    CHECK(register_write(&vm, K3_MMIO_TIMER_CTRL, 2)); /* disable + acknowledge */
    CHECK(!vm.timer.enabled && vm.irq_pending == 0);
    CHECK(register_read(&vm, K3_MMIO_TIMER_CTRL) == 0); /* command bits not latched */
    CHECK(register_write(&vm, K3_MMIO_TIMER_CTRL, 4));
    CHECK(vm.irq_pending == 1 && !vm.timer.enabled);
    CHECK(!register_write(&vm, K3_MMIO_TIMER_INT, -1));
    CHECK(vm.timer.interval == 3 && vm.irq_pending == 1);
    CHECK(!register_write(&vm, K3_MMIO_TIMER_CTRL, 10)); /* read-only pending bit */
    CHECK(vm.irq_pending == 1);
    CHECK(register_write(&vm, K3_MMIO_TIMER_CTRL, 2));
    CHECK(register_write(&vm, K3_MMIO_TIMER_INT, K3_WORD_MAX));
    CHECK(register_write(&vm, K3_MMIO_TIMER_CTRL, 1));
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.timer.remaining == (uint64_t)K3_WORD_MAX - 1);
    CHECK(register_write(&vm, K3_MMIO_TIMER_INT, 0));
    CHECK(!vm.timer.enabled && vm.timer.remaining == 0);
    CHECK(register_write(&vm, K3_MMIO_TIMER_INT, 1));
    CHECK(register_write(&vm, K3_MMIO_TIMER_CTRL, 1));
    CHECK(k3_vm_run(&vm, 5, NULL) == K3_VM_RUNNING);
    CHECK(vm.irq_pending == 1 && vm.pc == 20);
    k3_vm_reset(&vm);
    CHECK(!vm.timer.enabled && vm.timer.interval == 0 && vm.timer.remaining == 0);
    CHECK(vm.irq_pending == 0);
    k3_vm_destroy(&other);
    k3_vm_destroy(&vm);
}

static void disk_op(k3_vm *vm, int command, int status)
{
    CHECK(register_write(vm, K3_MMIO_DISK_CMD, command));
    CHECK_EQ_I64(register_read(vm, K3_MMIO_DISK_STATUS), status);
}

/* Independent K3D1 fixture. A prefix write must preserve the remainder of
 * a packed group and the old file must survive attach and abort unchanged. */
static void legacy_fixture(const char *name, unsigned char pair)
{
    static unsigned char data[12 + 256 * 432] = {'K','3','D',1,27,64,0,1};
    data[12 + 255 * 432] = pair;
    data[12 + 255 * 432 + 6] = 0x80; /* cell 1, trit 0 = -1 */
    uint32_t crc = UINT32_MAX;
    for (size_t i = 12; i < sizeof(data); i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    for (int i = 0; i < 4; i++) data[8+i] = (unsigned char)(~crc >> (i * 8));
    int fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    CHECK(fd >= 0 && write(fd, data, sizeof(data)) == (ssize_t)sizeof(data));
    CHECK(close(fd) == 0);
}

static void test_disk_upgrade(k3_vm *vm, const char *name)
{
    legacy_fixture(name, 3);
    CHECK(!k3_io_disk_attach(name)); /* invalid trit with a valid CRC */
    legacy_fixture(name, 1);
    CHECK(k3_io_disk_attach(name));
    CHECK_EQ_I64(register_read(vm, K3_MMIO_DISK_CAPACITY), 6561);
    CHECK(register_write(vm, K3_MMIO_DISK_DMA_ADDR, 400));
    CHECK(register_write(vm, K3_MMIO_DISK_COUNT, 2));
    CHECK(register_write(vm, K3_MMIO_DISK_SECTOR, 6561));
    disk_op(vm, K3_DISK_CMD_READ, -1);
    CHECK(register_write(vm, K3_MMIO_DISK_SECTOR, 6560));
    disk_op(vm, K3_DISK_CMD_READ, 0);
    CHECK_EQ_I64(register_read(vm, 400), 0);
    CHECK_EQ_I64(register_read(vm, 401), 0);
    CHECK(register_write(vm, K3_MMIO_DISK_SECTOR, 255));
    disk_op(vm, K3_DISK_CMD_READ, 0);
    CHECK_EQ_I64(register_read(vm, 400), 1);
    CHECK_EQ_I64(register_read(vm, 401), -1);
    CHECK(register_write(vm, K3_MMIO_DISK_COUNT, 1));
    CHECK(register_write(vm, 400, -729));
    disk_op(vm, K3_DISK_CMD_BEGIN, 0);
    disk_op(vm, K3_DISK_CMD_WRITE, 0);
    disk_op(vm, K3_DISK_CMD_ABORT, 0);
    int fd = open(name, O_RDONLY);
    CHECK(fd >= 0 && lseek(fd, 0, SEEK_END) == 12 + 256 * 432);
    CHECK(close(fd) == 0);
    disk_op(vm, K3_DISK_CMD_WRITE, 0);
    CHECK(k3_io_disk_attach(NULL));
    CHECK(k3_io_disk_attach(name));
    CHECK(register_write(vm, K3_MMIO_DISK_COUNT, 2));
    CHECK(register_write(vm, 401, 0));
    disk_op(vm, K3_DISK_CMD_READ, 0);
    CHECK_EQ_I64(register_read(vm, 400), -729);
    CHECK_EQ_I64(register_read(vm, 401), -1);
    CHECK(k3_io_disk_attach(NULL));
    CHECK(unlink(name) == 0);
}

static void test_disk_persistence(void)
{
    char dir[] = "/tmp/k3-disk-test.XXXXXX";
    char name[128], other[128];
    k3_vm vm;
    CHECK(mkdtemp(dir) != NULL);
    snprintf(name, sizeof(name), "%s/data.k3d", dir);
    snprintf(other, sizeof(other), "%s/other", dir);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    k3_io_attach(&vm);
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_DISK_PERSISTENT), 0);
    CHECK(k3_io_disk_attach(name));
    CHECK_EQ_I64(register_read(&vm, K3_MMIO_DISK_PERSISTENT), 1);
    CHECK(register_write(&vm, K3_MMIO_DISK_SECTOR, K3_DISK_MAX_SECTORS - 1));
    CHECK(register_write(&vm, K3_MMIO_DISK_DMA_ADDR, 400));
    CHECK(register_write(&vm, K3_MMIO_DISK_COUNT, 3));
    CHECK(register_write(&vm, 400, -3812798742493LL));
    CHECK(register_write(&vm, 401, 0));
    CHECK(register_write(&vm, 402, 3812798742493LL));
    disk_op(&vm, K3_DISK_CMD_WRITE, 0);
    disk_op(&vm, K3_DISK_CMD_BEGIN, 0);
    disk_op(&vm, K3_DISK_CMD_BEGIN, -1);
    CHECK(register_write(&vm, 401, -2026));
    disk_op(&vm, K3_DISK_CMD_WRITE, 0);
    disk_op(&vm, K3_DISK_CMD_ABORT, 0);
    disk_op(&vm, K3_DISK_CMD_READ, 0);
    CHECK_EQ_I64(register_read(&vm, 401), 0);
    disk_op(&vm, K3_DISK_CMD_BEGIN, 0);
    CHECK(register_write(&vm, 401, -729));
    disk_op(&vm, K3_DISK_CMD_WRITE, 0);
    disk_op(&vm, K3_DISK_CMD_SYNC, 0);
    int fd = open(name, O_RDWR);
    CHECK(fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0);
    CHECK(close(fd) == 0);
    disk_op(&vm, K3_DISK_CMD_BEGIN, 0);
    CHECK(register_write(&vm, 401, 42));
    disk_op(&vm, K3_DISK_CMD_WRITE, 0);
    CHECK(k3_io_disk_attach(NULL));
    CHECK(k3_io_disk_attach(name));
    disk_op(&vm, K3_DISK_CMD_READ, 0);
    CHECK_EQ_I64(register_read(&vm, 400), -3812798742493LL);
    CHECK_EQ_I64(register_read(&vm, 401), -729);
    CHECK_EQ_I64(register_read(&vm, 402), 3812798742493LL);
    /* A replaced path must never be overwritten on a later sync. */
    CHECK(rename(name, other) == 0);
    CHECK(symlink(other, name) == 0);
    CHECK(register_write(&vm, 401, 123));
    disk_op(&vm, K3_DISK_CMD_WRITE, -1);
    disk_op(&vm, K3_DISK_CMD_READ, 0);
    CHECK_EQ_I64(register_read(&vm, 401), -729);
    CHECK(k3_io_disk_attach(NULL));
    CHECK(!k3_io_disk_attach(name));
    CHECK(unlink(name) == 0);
    fd = open(other, O_RDWR);
    CHECK(fd >= 0);
    unsigned char byte = 0;
    CHECK(pread(fd, &byte, 1, 321) == 1);
    byte ^= 1;
    CHECK(pwrite(fd, &byte, 1, 321) == 1);
    CHECK(close(fd) == 0);
    CHECK(!k3_io_disk_attach(other));
    CHECK(truncate(other, 1) == 0);
    CHECK(!k3_io_disk_attach(other));
    CHECK(unlink(other) == 0);
    test_disk_upgrade(&vm, other);
    CHECK(rmdir(dir) == 0);
    k3_vm_destroy(&vm);
}

static void test_disk_controller(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    k3_io_attach(&vm);

    bt_word halt_op = encode_none(OP_HALT);

    /* 1. Query disk capacity: LI r1, #5025; LOAD r0, [r1]; HALT */
    encode_li(&vm, 0, 1, K3_MMIO_DISK_CAPACITY);
    encode_load(&vm, 2, 0, 1);
    k3_vm_set_mem(&vm, 3, &halt_op);

    uint64_t executed = 0;
    k3_vm_status status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), K3_DISK_MAX_SECTORS);

    /* 2. Write pattern into RAM at 200..203 */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);
    for (int i = 0; i < 4; ++i) {
        bt_word w;
        bt_word_from_i64(100 + i * 11, &w);
        CHECK(k3_vm_set_mem(&vm, (k3_addr)(200 + i), &w));
    }

    /* Program to trigger DMA Write of 4 words from RAM 200 to sector 12:
     * 0: LI r0, #12;   LI r1, #5020; STORE r0, [r1]  ; sector = 12
     * 6: LI r0, #200;  LI r1, #5021; STORE r0, [r1]  ; dma_addr = 200
     * 12: LI r0, #4;   LI r1, #5022; STORE r0, [r1]  ; count = 4
     * 18: LI r0, #2;   LI r1, #5023; STORE r0, [r1]  ; cmd = DISK_CMD_WRITE (2)
     * 24: LI r1, #5024; LOAD r0, [r1]                ; load status
     * 27: HALT
     */
    encode_li(&vm, 0, 0, 12);
    encode_li(&vm, 2, 1, K3_MMIO_DISK_SECTOR);
    encode_store(&vm, 4, 0, 1);

    encode_li(&vm, 5, 0, 200);
    encode_li(&vm, 7, 1, K3_MMIO_DISK_DMA_ADDR);
    encode_store(&vm, 9, 0, 1);

    encode_li(&vm, 10, 0, 4);
    encode_li(&vm, 12, 1, K3_MMIO_DISK_COUNT);
    encode_store(&vm, 14, 0, 1);

    encode_li(&vm, 15, 0, K3_DISK_CMD_WRITE);
    encode_li(&vm, 17, 1, K3_MMIO_DISK_CMD);
    encode_store(&vm, 19, 0, 1);

    encode_li(&vm, 20, 1, K3_MMIO_DISK_STATUS);
    encode_load(&vm, 22, 0, 1);
    k3_vm_set_mem(&vm, 23, &halt_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), K3_DISK_STATUS_IDLE);

    /* 3. Clear RAM at 300..303 and DMA Read from sector 12 into RAM 300 */
    k3_vm_reset(&vm);
    k3_io_attach(&vm);

    /* Program to trigger DMA Read from sector 12 into RAM 300:
     * 0: LI r0, #12;   LI r1, #5020; STORE r0, [r1]  ; sector = 12
     * 5: LI r0, #300;  LI r1, #5021; STORE r0, [r1]  ; dma_addr = 300
     * 10: LI r0, #4;   LI r1, #5022; STORE r0, [r1]  ; count = 4
     * 15: LI r0, #1;   LI r1, #5023; STORE r0, [r1]  ; cmd = DISK_CMD_READ (1)
     * 20: LI r1, #5024; LOAD r0, [r1]                ; load status
     * 23: HALT
     */
    encode_li(&vm, 0, 0, 12);
    encode_li(&vm, 2, 1, K3_MMIO_DISK_SECTOR);
    encode_store(&vm, 4, 0, 1);

    encode_li(&vm, 5, 0, 300);
    encode_li(&vm, 7, 1, K3_MMIO_DISK_DMA_ADDR);
    encode_store(&vm, 9, 0, 1);

    encode_li(&vm, 10, 0, 4);
    encode_li(&vm, 12, 1, K3_MMIO_DISK_COUNT);
    encode_store(&vm, 14, 0, 1);

    encode_li(&vm, 15, 0, K3_DISK_CMD_READ);
    encode_li(&vm, 17, 1, K3_MMIO_DISK_CMD);
    encode_store(&vm, 19, 0, 1);

    encode_li(&vm, 20, 1, K3_MMIO_DISK_STATUS);
    encode_load(&vm, 22, 0, 1);
    k3_vm_set_mem(&vm, 23, &halt_op);

    status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), K3_DISK_STATUS_IDLE);

    /* Verify RAM at 300..303 matches the original pattern */
    for (int i = 0; i < 4; ++i) {
        bt_word read_w;
        int64_t val = 0;
        CHECK(k3_vm_get_mem(&vm, (k3_addr)(300 + i), &read_w));
        CHECK(bt_word_to_i64(&read_w, &val));
        CHECK_EQ_I64(val, 100 + i * 11);
    }
    k3_vm_destroy(&vm);
}

static void test_memory_protection(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    k3_io_attach(&vm);

    /* Set user space bounds: 2000..4000 */
    k3_vm_set_user_bounds(&vm, 2000, 4000);
    k3_addr b = 0, l = 0;
    k3_vm_get_user_bounds(&vm, &b, &l);
    CHECK_EQ_I64(b, 2000);
    CHECK_EQ_I64(l, 4000);

    /* 1. In User Mode, code at 2000 loads from 2500 (inside bounds): succeeds */
    bt_word w;
    bt_word_from_i64(555, &w);
    CHECK(k3_vm_set_mem(&vm, 2500, &w));

    /* Code at 2000: LI r1, #2500; LOAD r0, [r1]; */
    encode_li(&vm, 2000, 1, 2500);
    encode_load(&vm, 2002, 0, 1);
    /* In user mode, HALT traps as ILLEGAL, so we leave it to stop or check */
    vm.pc = 2000;
    k3_vm_set_mode(&vm, K3_MODE_USER);

    k3_vm_step(&vm); /* executes LI r1, #2500, pc -> 2002 */
    CHECK_EQ_I64(vm.status, K3_VM_RUNNING);
    k3_vm_step(&vm); /* executes LOAD r0, [r1], pc -> 2003 */
    CHECK_EQ_I64(vm.status, K3_VM_RUNNING);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), 555);

    /* 2. In User Mode, attempting to LOAD from address 500 (below user_base 2000) traps with MEMORY */
    k3_vm_reset(&vm);
    k3_vm_set_user_bounds(&vm, 2000, 4000);
    encode_li(&vm, 2000, 1, 500);
    encode_load(&vm, 2002, 0, 1);
    vm.pc = 2000;
    k3_vm_set_mode(&vm, K3_MODE_USER);

    k3_vm_step(&vm); /* LI r1, #500 */
    k3_vm_step(&vm); /* LOAD r0, [r1] where r1=500 -> TRAP MEMORY! */
    CHECK_EQ_I64(vm.status, K3_VM_TRAPPED);
    CHECK_EQ_I64(vm.trap_reason, K3_TRAP_MEMORY);

    /* 3. In User Mode, attempting to STORE to address 5012 (above user_limit 4000) traps with MEMORY */
    k3_vm_reset(&vm);
    k3_vm_set_user_bounds(&vm, 2000, 4000);
    encode_li(&vm, 2000, 0, 42);
    encode_li(&vm, 2002, 1, K3_MMIO_SYS_LEDS);
    encode_store(&vm, 2004, 0, 1);
    vm.pc = 2000;
    k3_vm_set_mode(&vm, K3_MODE_USER);

    k3_vm_step(&vm); /* LI r0, #42 */
    k3_vm_step(&vm); /* LI r1, #5012 */
    k3_vm_step(&vm); /* STORE r0, [r1] where r1=5012 -> TRAP MEMORY! */
    CHECK_EQ_I64(vm.status, K3_VM_TRAPPED);
    CHECK_EQ_I64(vm.trap_reason, K3_TRAP_MEMORY);
    k3_vm_destroy(&vm);
}

static void test_fallback_to_memory(void)
{
    k3_vm vm = {0};
    k3_vm_destroy(&vm);
    k3_vm_init(&vm, NULL);
    k3_io_init();
    k3_io_attach(&vm);

    /* Write normal RAM at address 1000 */
    bt_word w;
    bt_word_from_i64(777, &w);
    CHECK(k3_vm_set_mem(&vm, 1000, &w));

    /* Load from address 1000 through VM: should read 777 because not MMIO */
    encode_li(&vm, 0, 1, 1000);
    encode_load(&vm, 2, 0, 1);
    bt_word halt_op = encode_none(OP_HALT);
    k3_vm_set_mem(&vm, 3, &halt_op);

    uint64_t executed = 0;
    k3_vm_status status = k3_vm_run(&vm, 100, &executed);
    CHECK_EQ_I64(status, K3_VM_HALTED);
    CHECK_EQ_I64(helper_get_reg(&vm, 0), 777);
    k3_vm_destroy(&vm);
}

int main(void)
{
    test_standard_mmio_read();
    test_standard_mmio_write();
    test_custom_device();
    test_hardware_interrupts();
    test_instruction_timer();
    test_network();
    test_crypto();
    test_framebuffer();
    test_disk_controller();
    test_disk_persistence();
    test_memory_protection();
    test_fallback_to_memory();

    printf("test_io: %d checks, %d failures\n", g_checks, g_failures);
    return (g_failures == 0) ? 0 : 1;
}

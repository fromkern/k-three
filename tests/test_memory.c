/* Full-width addressing and host-managed MMU regression tests. */
#include "vm.h"
#include "isa.h"
#include "io.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static unsigned checks, failures, cases;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static bt_word word(int64_t value)
{
    bt_word w; bt_word_set_value(&w, value); return w;
}
static bt_word instruction(unsigned op, unsigned a, unsigned b, int64_t imm)
{
    bt_word w; bt_word_zero(&w);
    unsigned fields[] = {op, a, b};
    unsigned starts[] = {0, 4, 6}, widths[] = {4, 2, 2};
    for (unsigned k = 0; k < 3; ++k) {
        for (unsigned j = 0; j < widths[k]; ++j) {
            w.t[starts[k] + j] = (trit_t)((int)(fields[k] % 3) - 1);
            fields[k] /= 3;
        }
    }
    CHECK(bt_from_i64(imm, w.t + 10, 17));
    return w;
}
static bt_word pointer(k3_addr addr)
{
    int64_t v = 0; CHECK(k3_address_to_value(addr, &v)); return word(v);
}
static k3_addr page(k3_addr address)
{ return address / K3_PAGE_WORDS * K3_PAGE_WORDS; }
static int64_t get(const k3_vm *vm, k3_addr addr)
{
    bt_word w = word(0); CHECK(k3_vm_get_mem(vm, addr, &w)); return bt_word_value(&w);
}

static void address_model(void)
{
    ++cases;
    const int64_t values[] = {K3_WORD_MIN, -1, 0, 1, K3_WORD_MAX};
    const k3_addr addresses[] = {(k3_addr)K3_WORD_MAX + 1, K3_ADDRESS_MAX, 0, 1, K3_WORD_MAX};
    for (size_t i = 0; i < 5; ++i) {
        k3_addr a; int64_t v;
        CHECK(k3_address_from_value(values[i], &a)); CHECK(a == addresses[i]);
        CHECK(k3_address_to_value(a, &v)); CHECK(v == values[i]);
    }
    k3_addr a = 0; int64_t v;
    CHECK(!k3_address_from_value(K3_WORD_MIN - 1, &a));
    CHECK(!k3_address_from_value(K3_WORD_MAX + 1, &a));
    CHECK(!k3_address_to_value(K3_ADDRESS_SPACE_WORDS, &v));
    CHECK(!k3_address_to_value(UINT64_MAX, &v));
    CHECK(k3_address_add(K3_ADDRESS_MAX, 0, &a) && a == K3_ADDRESS_MAX);
    CHECK(!k3_address_add(K3_ADDRESS_MAX, 1, &a));
    CHECK(!k3_address_add(0, -1, &a));
    CHECK(!k3_address_add(1, INT64_MIN, &a));
    CHECK(!k3_address_add(UINT64_MAX, 0, &a));
    CHECK(k3_address_range(K3_ADDRESS_MAX, 1));
    CHECK(!k3_address_range(K3_ADDRESS_MAX, 2));
    CHECK(!k3_address_range(1, UINT64_MAX));
}

static void high_execution(void)
{
    const k3_addr bases[] = {7000, UINT64_C(65536), UINT64_C(4294967296), K3_ADDRESS_MAX - 6};
    for (size_t i = 0; i < 4; ++i) {
        ++cases;
        k3_vm vm; k3_vm_init(&vm, NULL);
        CHECK(vm.memory.frame_count == 0);
        bt_word program[] = {instruction(K3_OP_LI, 0, 0, 0), word(42),
            instruction(K3_OP_LI, 1, 0, 0), pointer(bases[i] + 5),
            instruction(K3_OP_JMP, 1, 0, 0), instruction(K3_OP_HALT, 0, 0, 0)};
        CHECK(k3_vm_load(&vm, program, 6, bases[i]));
        CHECK(k3_vm_set_pc(&vm, bases[i]));
        CHECK(k3_vm_run(&vm, 20, NULL) == K3_VM_HALTED);
        CHECK(bt_word_value(&vm.regs[0]) == 42);
        CHECK(vm.stop_pc == bases[i] + 5);
        CHECK(vm.instruction_count == 4);
        CHECK(vm.memory.frame_count <= 2);
        CHECK(vm.memory.bytes + sizeof(vm) < 50000);
        if (i == 3) printf("upper_address_demo: pc=%" PRIu64 " frames=%zu mapped_words=%zu dynamic_bytes=%zu vm_bytes=%zu total_bytes=%zu\n",
            vm.stop_pc, vm.memory.frame_count, k3_vm_memory_words(&vm),
            vm.memory.bytes, sizeof(vm), vm.memory.bytes + sizeof(vm));
        k3_vm_destroy(&vm);
    }
    ++cases;
    k3_vm vm; k3_vm_init(&vm, NULL);
    bt_word nop = instruction(K3_OP_NOP, 0, 0, 0);
    CHECK(k3_vm_load(&vm, &nop, 1, K3_ADDRESS_MAX));
    CHECK(k3_vm_set_pc(&vm, K3_ADDRESS_MAX));
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.pc == K3_ADDRESS_SPACE_WORDS);
    CHECK(k3_vm_step(&vm) == K3_VM_TRAPPED);
    CHECK(vm.fault.address == K3_ADDRESS_SPACE_WORDS && vm.fault.cause == K3_FAULT_ADDRESS);
    CHECK(vm.instruction_count == 1);
    k3_vm_destroy(&vm);

    ++cases;
    k3_vm_init(&vm, NULL);
    bt_word li = instruction(K3_OP_LI, 0, 0, 0);
    CHECK(k3_vm_load(&vm, &li, 1, K3_ADDRESS_MAX));
    CHECK(k3_vm_set_pc(&vm, K3_ADDRESS_MAX));
    CHECK(k3_vm_step(&vm) == K3_VM_TRAPPED);
    CHECK(vm.fault.address == K3_ADDRESS_SPACE_WORDS && vm.instruction_count == 1);
    CHECK(bt_word_value(&vm.regs[0]) == 0);
    k3_vm_destroy(&vm);
}

static void sparse_and_allocation(void)
{
    ++cases;
    k3_vm vm; k3_vm_init(&vm, NULL);
    size_t initial = vm.memory.bytes;
    k3_addr high = page(K3_ADDRESS_MAX);
    bt_word out = word(99), value = word(5);
    CHECK(!k3_vm_get_mem(&vm, high, &out));
    CHECK(!k3_vm_set_memory_limit(&vm, initial - 1));
    CHECK(k3_vm_set_memory_limit(&vm, initial));
    CHECK(!k3_vm_map_page(&vm, 0, high, high, K3_MEM_RWX));
    CHECK(vm.memory.bytes == initial && vm.memory.frame_count == 0);
    CHECK(k3_vm_set_memory_limit(&vm, K3_MEMORY_DEFAULT_LIMIT));
    CHECK(k3_vm_map_page(&vm, 0, high, high, K3_MEM_RWX | K3_MEM_USER));
    CHECK(get(&vm, high) == 0 && vm.memory.frame_count == 0);
    size_t mapped = vm.memory.bytes;
    CHECK(k3_vm_set_memory_limit(&vm, mapped));
    CHECK(!k3_vm_set_mem(&vm, high, &value));
    CHECK(vm.fault.cause == K3_FAULT_LIMIT && vm.fault.address == high);
    CHECK(get(&vm, high) == 0 && vm.memory.bytes == mapped);
    CHECK(k3_vm_set_memory_limit(&vm, K3_MEMORY_DEFAULT_LIMIT));
    CHECK(k3_vm_set_mem(&vm, high, &value));
    size_t frame_bytes = vm.memory.bytes - mapped;
    CHECK(frame_bytes >= 729 * sizeof(bt_word));
    CHECK(k3_vm_unmap_page(&vm, 0, high));
    CHECK(vm.memory.frame_count == 0 && vm.memory.bytes == initial);
    CHECK(!k3_vm_get_mem(&vm, high, &out));
    CHECK(!k3_vm_map_page(&vm, 0, high + 1, high, K3_MEM_R));
    CHECK(!k3_vm_map_page(&vm, 0, high, K3_ADDRESS_SPACE_WORDS, K3_MEM_R));
    CHECK(!k3_vm_map_page(&vm, 0, high, high, 0x80));

    /* A failed cross-page load must roll back mappings, frames and contents. */
    k3_addr base = page(UINT64_C(4294967296)) + 728;
    bt_word pair[] = {word(17), word(18)};
    CHECK(k3_vm_set_memory_limit(&vm, initial + frame_bytes + 128));
    CHECK(!k3_vm_load(&vm, pair, 2, base));
    CHECK(vm.memory.bytes == initial && vm.memory.frame_count == 0);
    CHECK(!k3_vm_get_mem(&vm, base, &out));
    CHECK(k3_vm_set_memory_limit(&vm, K3_MEMORY_DEFAULT_LIMIT));
    CHECK(k3_vm_load(&vm, pair, 2, base));
    CHECK(get(&vm, base) == 17 && get(&vm, base + 1) == 18);
    CHECK(vm.memory.frame_count == 2);
    CHECK(k3_vm_unmap_page(&vm, 0, page(base)));
    CHECK(k3_vm_unmap_page(&vm, 0, page(base + 1)));
    CHECK(vm.memory.bytes == initial);
    k3_vm_destroy(&vm);
    CHECK(vm.memory.bytes == 0 && vm.memory.frames[0] == NULL);
    k3_vm_destroy(&vm);
}

static void permissions(void)
{
    ++cases;
    k3_vm vm; k3_vm_init(&vm, NULL);
    k3_addr high = page(UINT64_C(4294967296));
    bt_word halt = instruction(K3_OP_HALT, 0, 0, 0), out;
    CHECK(k3_vm_load(&vm, &halt, 1, high));
    CHECK(k3_vm_protect_page(&vm, 0, high, K3_MEM_R));
    CHECK(k3_vm_get_mem(&vm, high, &out));
    CHECK(!k3_vm_set_mem(&vm, high, &halt));
    CHECK(!k3_vm_set_pc(&vm, high));
    vm.pc = high;
    CHECK(k3_vm_step(&vm) == K3_VM_TRAPPED);
    CHECK(vm.fault.cause == K3_FAULT_PERMISSION && vm.fault.access == K3_MEM_X);
    CHECK(vm.instruction_count == 0);
    k3_vm_reset(&vm);
    CHECK(k3_vm_protect_page(&vm, 0, high, K3_MEM_X));
    CHECK(!k3_vm_get_mem(&vm, high, &out));
    CHECK(k3_vm_set_pc(&vm, high));
    CHECK(k3_vm_step(&vm) == K3_VM_HALTED);
    k3_vm_reset(&vm);
    CHECK(k3_vm_protect_page(&vm, 0, high, K3_MEM_W));
    CHECK(k3_vm_set_tryte(&vm, high * 3 + 2, -7));
    CHECK(!k3_vm_get_mem(&vm, high, &out));
    CHECK(k3_vm_protect_page(&vm, 0, high, K3_MEM_R | K3_MEM_W));
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK(!k3_vm_get_mem(&vm, high, &out));
    CHECK(!k3_vm_set_mem(&vm, high, &halt));
    CHECK(!k3_vm_map_page(&vm, 1, high, high, K3_MEM_RWX));
    CHECK(!k3_vm_unmap_page(&vm, 0, high));
    CHECK(!k3_vm_protect_page(&vm, 0, high, K3_MEM_RWX | K3_MEM_USER));
    CHECK(!k3_vm_create_space(&vm, 7));
    CHECK(!k3_vm_switch_space(&vm, 0));
    CHECK(!k3_vm_set_memory_limit(&vm, SIZE_MAX));
    CHECK(!k3_vm_load(&vm, &halt, 1, 10000));
    k3_vm_set_mode(&vm, K3_MODE_KERNEL);
    CHECK(k3_vm_protect_page(&vm, 0, high, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK(k3_vm_get_mem(&vm, high, &out));
    CHECK(bt_word_tryte_value(&out, 2) == -7);
    k3_vm_destroy(&vm);
}

static void cross_page_and_trytes(void)
{
    ++cases;
    k3_vm vm; k3_vm_init(&vm, NULL);
    k3_addr base = page(UINT64_C(4294967296)) + 728;
    bt_word program[] = {instruction(K3_OP_LI, 0, 0, 0), word(456), instruction(K3_OP_HALT, 0, 0, 0)};
    CHECK(k3_vm_load(&vm, program, 3, base));
    CHECK(k3_vm_protect_page(&vm, 0, page(base + 1), K3_MEM_R | K3_MEM_W));
    CHECK(k3_vm_set_pc(&vm, base));
    CHECK(k3_vm_step(&vm) == K3_VM_TRAPPED);
    CHECK(vm.fault.address == base + 1 && vm.fault.access == K3_MEM_X);
    CHECK(bt_word_value(&vm.regs[0]) == 0);
    k3_vm_reset(&vm);
    CHECK(k3_vm_protect_page(&vm, 0, page(base + 1), K3_MEM_RWX | K3_MEM_USER));
    CHECK(k3_vm_set_pc(&vm, base));
    CHECK(k3_vm_run(&vm, 3, NULL) == K3_VM_HALTED);
    CHECK(bt_word_value(&vm.regs[0]) == 456);
    CHECK(k3_vm_set_tryte(&vm, base * 3 + 2, -123));
    CHECK(k3_vm_set_tryte(&vm, (base + 1) * 3, 321));
    tryte_t t;
    CHECK(k3_vm_get_tryte(&vm, base * 3 + 2, &t) && t == -123);
    CHECK(k3_vm_get_tryte(&vm, (base + 1) * 3, &t) && t == 321);
    CHECK(!k3_vm_get_tryte(&vm, K3_ADDRESS_SPACE_WORDS * 3, &t));
    CHECK(!k3_vm_set_tryte(&vm, UINT64_MAX, 0));

    k3_vm_reset(&vm);
    bt_word top = word(0);
    CHECK(k3_vm_load(&vm, &top, 1, K3_ADDRESS_MAX));
    bt_word ops[] = {instruction(K3_OP_LI, 1, 0, 0), pointer(K3_ADDRESS_MAX),
        instruction(K3_OP_LDI, 0, 0, -9), instruction(K3_OP_STT, 0, 1, 3),
        instruction(K3_OP_LDT, 2, 1, 3), instruction(K3_OP_HALT, 0, 0, 0)};
    CHECK(k3_vm_load(&vm, ops, 6, 0));
    CHECK(k3_vm_run(&vm, 20, NULL) == K3_VM_HALTED);
    CHECK(bt_word_value(&vm.regs[2]) == -9);
    CHECK(k3_vm_get_tryte(&vm, K3_ADDRESS_MAX * 3 + 2, &t) && t == -9);
    k3_vm_destroy(&vm);
}

static void address_spaces_and_traps(void)
{
    ++cases;
    k3_vm vm; k3_vm_init(&vm, NULL);
    size_t initial = vm.memory.bytes;
    k3_addr va = page(UINT64_C(4294967296)), pa = va + K3_PAGE_WORDS;
    CHECK(k3_vm_create_space(&vm, 1)); CHECK(k3_vm_create_space(&vm, 2));
    CHECK(!k3_vm_create_space(&vm, 1)); CHECK(!k3_vm_switch_space(&vm, 999));
    CHECK(k3_vm_switch_space(&vm, 1));
    bt_word initial_word = word(123);
    CHECK(!k3_vm_load(&vm, &initial_word, 1, 0));
    CHECK(k3_vm_switch_space(&vm, 0));
    CHECK(k3_vm_map_page(&vm, 1, va, pa, K3_MEM_RWX | K3_MEM_USER));
    CHECK(k3_vm_map_page(&vm, 2, va, pa + K3_PAGE_WORDS, K3_MEM_RWX | K3_MEM_USER));
    CHECK(k3_vm_switch_space(&vm, 1));
    bt_word v = word(111); CHECK(k3_vm_set_mem(&vm, va, &v));
    CHECK(k3_vm_switch_space(&vm, 2)); CHECK(get(&vm, va) == 0);
    v = word(222); CHECK(k3_vm_set_mem(&vm, va, &v));
    CHECK(k3_vm_switch_space(&vm, 1)); CHECK(get(&vm, va) == 111);
    CHECK(k3_vm_map_page(&vm, 1, va + K3_PAGE_WORDS, pa, K3_MEM_R | K3_MEM_W));
    CHECK(get(&vm, va + K3_PAGE_WORDS) == 111);
    CHECK(k3_vm_unmap_page(&vm, 1, va)); CHECK(get(&vm, va + K3_PAGE_WORDS) == 111);
    CHECK(vm.memory.frame_count == 2);
    CHECK(k3_vm_switch_space(&vm, 0));
    CHECK(k3_vm_drop_space(&vm, 1)); CHECK(k3_vm_drop_space(&vm, 2));
    CHECK(vm.memory.frame_count == 0 && vm.memory.bytes == initial);

    /* Supervisor trap handler resides in ASID 0; ERET restores high user PC/ASID. */
    CHECK(k3_vm_create_space(&vm, 3));
    CHECK(k3_vm_map_page(&vm, 3, va, pa, K3_MEM_RWX | K3_MEM_USER));
    k3_addr handler = K3_ADDRESS_MAX - 10;
    bt_word eret = instruction(K3_OP_ERET, 0, 0, 0);
    CHECK(k3_vm_load(&vm, &eret, 1, handler));
    k3_vm_set_trap_vector(&vm, (int64_t)handler);
    CHECK(k3_vm_switch_space(&vm, 3));
    bt_word code[] = {instruction(K3_OP_TRAP, 0, 0, 7), instruction(K3_OP_NOP, 0, 0, 0)};
    CHECK(k3_vm_load(&vm, code, 2, va));
    CHECK(k3_vm_set_pc(&vm, va)); k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.asid == 0 && vm.pc == handler && vm.saved_pc == va + 1 && vm.saved_asid == 3);
    CHECK(k3_vm_step(&vm) == K3_VM_RUNNING);
    CHECK(vm.asid == 3 && vm.pc == va + 1 && vm.mode == K3_MODE_USER);
    k3_vm_destroy(&vm);
}

static void devices_and_dma(void)
{
    ++cases;
    k3_vm vm; k3_io_init(); k3_vm_init(&vm, NULL); k3_io_attach(&vm);
    k3_addr va = page(UINT64_C(4294967296));
    CHECK(k3_vm_map_page(&vm, 0, va, page(K3_MMIO_BASE), K3_MEM_RWX | K3_MEM_USER));
    k3_addr alias = va + K3_MMIO_SYS_LEDS % K3_PAGE_WORDS;
    bt_word value = word(37), out;
    CHECK(k3_vm_write(&vm, alias, &value)); CHECK(k3_io_get_leds() == 37);
    CHECK(!k3_vm_get_mem(&vm, alias, &out));
    CHECK(!k3_vm_read(&vm, alias, K3_MEM_X, &out));
    CHECK(!k3_vm_dma_read(&vm, alias, &out, 1));
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK(!k3_vm_write(&vm, alias, &value)); CHECK(vm.fault.cause == K3_FAULT_DEVICE);
    CHECK(!k3_io_mmio_write(NULL, &vm, K3_MMIO_SYS_RESET, &value));
    CHECK(vm.mode == K3_MODE_USER && k3_io_get_leds() == 37);
    k3_vm_set_mode(&vm, K3_MODE_KERNEL);
    k3_addr ram = va + 2 * K3_PAGE_WORDS;
    CHECK(k3_vm_map_page(&vm, 0, ram, ram, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    CHECK(k3_vm_map_page(&vm, 0, ram + K3_PAGE_WORDS, ram + K3_PAGE_WORDS, K3_MEM_R | K3_MEM_USER));
    bt_word pair[] = {word(11), word(12)};
    CHECK(!k3_vm_dma_write(&vm, ram + 728, pair, 2));
    CHECK(get(&vm, ram + 728) == 0);
    CHECK(k3_vm_protect_page(&vm, 0, ram + K3_PAGE_WORDS, K3_MEM_R | K3_MEM_W | K3_MEM_USER));
    CHECK(k3_vm_dma_write(&vm, ram + 728, pair, 2));
    CHECK(k3_vm_dma_read(&vm, ram + 728, pair, 2));
    CHECK(bt_word_value(&pair[0]) == 11 && bt_word_value(&pair[1]) == 12);
    /* The simulated disk DMA must preserve the full-width target address. */
    bt_word sector = word(0), count = word(2), target = pointer(ram + 728), cmd = word(K3_DISK_CMD_WRITE);
    CHECK(k3_io_mmio_write(NULL, &vm, K3_MMIO_DISK_SECTOR, &sector));
    CHECK(k3_io_mmio_write(NULL, &vm, K3_MMIO_DISK_DMA_ADDR, &target));
    CHECK(k3_io_mmio_write(NULL, &vm, K3_MMIO_DISK_COUNT, &count));
    CHECK(k3_io_mmio_write(NULL, &vm, K3_MMIO_DISK_CMD, &cmd));
    CHECK(k3_vm_set_mem(&vm, ram + 728, &(bt_word){{0}}));
    cmd = word(K3_DISK_CMD_READ);
    CHECK(k3_io_mmio_write(NULL, &vm, K3_MMIO_DISK_CMD, &cmd));
    CHECK(get(&vm, ram + 728) == 11);
    CHECK(k3_vm_protect_page(&vm, 0, ram, K3_MEM_R));
    CHECK(k3_io_mmio_write(NULL, &vm, K3_MMIO_DISK_CMD, &cmd));
    CHECK(k3_io_mmio_read(NULL, &vm, K3_MMIO_DISK_STATUS, &out));
    CHECK(bt_word_value(&out) == K3_DISK_STATUS_ERROR);
    k3_vm_destroy(&vm);
}

static void resident_access(void)
{
    ++cases;
    const k3_addr va = page(K3_ADDRESS_MAX);
    const k3_addr pa = 9000 * K3_PAGE_WORDS;
    const unsigned rwxu = K3_MEM_RWX | K3_MEM_USER;
    bt_word a = word(91), b = word(-17), out;
    k3_vm vm;
    k3_vm_init(&vm, NULL);
    size_t initial = vm.memory.bytes;

    CHECK(k3_vm_map_page(&vm, 0, va, pa, rwxu));
    CHECK(k3_vm_write(&vm, va + 728, &a));
    CHECK(k3_vm_read(&vm, K3_ADDRESS_MAX, K3_MEM_X, &out));
    CHECK(bt_word_value(&out) == 91);
    CHECK(!k3_vm_read(&vm, K3_ADDRESS_SPACE_WORDS, K3_MEM_R, &out));
    CHECK(vm.fault.cause == K3_FAULT_ADDRESS);
    CHECK(k3_vm_protect_page(&vm, 0, va, K3_MEM_R | K3_MEM_USER));
    CHECK(!k3_vm_write(&vm, va + 728, &b));
    CHECK(vm.fault.cause == K3_FAULT_PERMISSION && vm.fault.physical == pa + 728);
    CHECK(!k3_vm_read(&vm, va + 728, K3_MEM_X, &out));
    CHECK(vm.fault.access == K3_MEM_X);
    k3_vm_set_user_bounds(&vm, va, va + 727);
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK(!k3_vm_read(&vm, va + 728, K3_MEM_R, &out));
    CHECK(vm.fault.user && vm.fault.cause == K3_FAULT_PERMISSION);
    CHECK(k3_vm_read(&vm, va + 727, K3_MEM_R, &out));
    k3_vm_set_mode(&vm, K3_MODE_KERNEL);
    CHECK(k3_vm_protect_page(&vm, 0, va, K3_MEM_RWX));
    k3_vm_set_mode(&vm, K3_MODE_USER);
    CHECK(!k3_vm_read(&vm, va + 727, K3_MEM_R, &out));
    k3_vm_set_mode(&vm, K3_MODE_KERNEL);

    /* Same virtual page, colliding ASIDs and a shared physical alias. */
    const uint32_t id = K3_RESIDENT_SLOTS;
    CHECK(k3_vm_create_space(&vm, id));
    CHECK(k3_vm_map_page(&vm, id, va, pa + K3_PAGE_WORDS, rwxu));
    CHECK(k3_vm_map_page(&vm, id, 0, pa, rwxu));
    CHECK(k3_vm_switch_space(&vm, id));
    CHECK(k3_vm_write(&vm, va + 728, &b));
    CHECK(k3_vm_read(&vm, va + 728, K3_MEM_R, &out) && bt_word_value(&out) == -17);
    CHECK(k3_vm_read(&vm, 728, K3_MEM_R, &out) && bt_word_value(&out) == 91);
    CHECK(k3_vm_dma_write(&vm, 728, &b, 1));
    CHECK(k3_vm_switch_space(&vm, 0));
    CHECK(k3_vm_read(&vm, va + 728, K3_MEM_R, &out) && bt_word_value(&out) == -17);
    CHECK(k3_memory_remap(&vm.memory, 0, va, pa + 2 * K3_PAGE_WORDS, rwxu));
    CHECK(k3_vm_read(&vm, va + 728, K3_MEM_R, &out) && bt_word_value(&out) == 0);
    CHECK(k3_vm_write(&vm, va + 728, &a));
    CHECK(k3_vm_read(&vm, va + 728, K3_MEM_R, &out) && bt_word_value(&out) == 91);
    CHECK(k3_vm_drop_space(&vm, id));
    CHECK(k3_vm_create_space(&vm, id));
    CHECK(k3_vm_switch_space(&vm, id));
    CHECK(!k3_vm_read(&vm, 728, K3_MEM_R, &out));
    CHECK(vm.fault.cause == K3_FAULT_UNMAPPED && vm.fault.asid == id);
    CHECK(k3_vm_switch_space(&vm, 0));
    CHECK(k3_vm_drop_space(&vm, id));

    /* A late device registration can cover just one cell of a warm page. */
    CHECK(k3_vm_read(&vm, va + 728, K3_MEM_R, &out));
    CHECK(k3_vm_add_device(&vm, pa + 2 * K3_PAGE_WORDS + 728, 1, K3_MEM_R | K3_MEM_W));
    CHECK(!k3_vm_read(&vm, va + 728, K3_MEM_R, &out));
    CHECK(vm.fault.cause == K3_FAULT_DEVICE);
    CHECK(!k3_vm_write(&vm, va + 728, &b));
    CHECK(k3_vm_read(&vm, va + 727, K3_MEM_R, &out));
    CHECK(k3_vm_unmap_page(&vm, 0, va));
    CHECK(!k3_vm_read(&vm, va + 727, K3_MEM_R, &out));
    CHECK(vm.fault.cause == K3_FAULT_UNMAPPED);
    CHECK(vm.memory.bytes == initial && vm.memory.frame_count == 0);
    k3_vm_destroy(&vm);
}

int main(void)
{
    address_model(); high_execution(); sparse_and_allocation(); permissions();
    cross_page_and_trytes(); address_spaces_and_traps(); devices_and_dma();
    resident_access();
    printf("test_memory: %u cases, %u checks, %u failures\n", cases, checks, failures);
    return failures ? 1 : 0;
}

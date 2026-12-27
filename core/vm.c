#define _DEFAULT_SOURCE

#include "vm.h"
#include "control.h"
#include "io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "isa.h"

#define K3_USES_A 0x1u
#define K3_USES_B 0x2u
#define K3_USES_C 0x4u

static bool translate(const k3_vm *vm, k3_addr address, unsigned access,
                      bool ram_only, k3_addr *pa, k3_page_fault *fault);

static int64_t word_value(const bt_word *w)
{
    int64_t value = 0;

    (void)bt_word_to_i64(w, &value);
    return value;
}

static void set_word_value(bt_word *w, int64_t value)
{
    (void)bt_word_from_i64(value, w);
}

/*
 * Decode an instruction's 17-trit immediate to a 27-trit word.
 */
static bt_word word_from_immediate(int32_t value)
{
    bt_word w;

    (void)bt_word_from_i64((int64_t)value, &w);
    return w;
}

static void enter_kernel_stack(k3_vm *vm)
{
    vm->saved_stack_switched = vm->mode == K3_MODE_USER && vm->control.stack_switch;
    if (vm->saved_stack_switched) {
        vm->saved_user_stack = vm->regs[7];
        int64_t value = 0;
        (void)k3_address_to_value(vm->control.kernel_stack, &value);
        bt_word_set_value(&vm->regs[7], value);
    }
}

static k3_vm_status set_trap(k3_vm *vm, k3_trap_reason reason,
                             int32_t code, k3_addr stop_pc)
{
    if (!vm->trap_context_valid && vm->trap_vector >= 0 &&
        (size_t)vm->trap_vector <= (int64_t)K3_VM_MAX_ADDRESS) {
        vm->saved_pc = (reason == K3_TRAP_EXPLICIT) ? vm->pc : stop_pc;
        vm->saved_mode = vm->mode;
        enter_kernel_stack(vm);
        vm->saved_asid = vm->asid;
        vm->asid = vm->trap_asid;
        vm->saved_irq_enabled = vm->irq_enabled;
        vm->irq_enabled = 0;
        vm->trap_context_valid = true;
        vm->mode = K3_MODE_KERNEL;
        vm->trap_reason = reason;
        vm->trap_code = code;
        vm->stop_pc = stop_pc;
        vm->pc = (k3_addr)vm->trap_vector;
        return K3_VM_RUNNING;
    }

    vm->status = K3_VM_TRAPPED;
    vm->trap_reason = reason;
    vm->trap_code = code;
    vm->stop_pc = stop_pc;
    return K3_VM_TRAPPED;
}

static k3_vm_status set_halt(k3_vm *vm, k3_addr stop_pc)
{
    vm->status = K3_VM_HALTED;
    vm->trap_reason = K3_TRAP_NONE;
    vm->trap_code = 0;
    vm->stop_pc = stop_pc;
    return K3_VM_HALTED;
}

static void notify_step(const k3_vm *vm)
{
    if (vm->callbacks.on_step != NULL) {
        vm->callbacks.on_step(vm->callbacks.user, vm);
    }
}

static void notify_stop(const k3_vm *vm)
{
    if (vm->callbacks.on_stop != NULL) {
        vm->callbacks.on_stop(vm->callbacks.user, vm);
    }
}

static unsigned required_fields(unsigned opcode)
{
    switch (opcode) {
    case K3_OP_MOV:
    case K3_OP_NEG:
    case K3_OP_LOAD:
    case K3_OP_STORE:
    case K3_OP_LDT:
    case K3_OP_STT:
        return K3_USES_A | K3_USES_B;

    case K3_OP_ADD:
    case K3_OP_SUB:
    case K3_OP_MUL:
    case K3_OP_CMP:
    case K3_OP_SHL:
    case K3_OP_SHR:
        return K3_USES_A | K3_USES_B | K3_USES_C;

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
        return K3_USES_A;

    case K3_OP_NOP:
    case K3_OP_HALT:
    case K3_OP_TRAP:
    case K3_OP_ERET:
        return 0;

    default:
        return 0;
    }
}

static bool fields_valid(unsigned opcode, unsigned a, unsigned b, unsigned c)
{
    unsigned required = required_fields(opcode);

    if ((required & K3_USES_A) != 0 && a >= K3_VM_REGISTER_COUNT) {
        return false;
    }
    if ((required & K3_USES_B) != 0 && b >= K3_VM_REGISTER_COUNT) {
        return false;
    }
    if ((required & K3_USES_C) != 0 && c >= K3_VM_REGISTER_COUNT) {
        return false;
    }
    return true;
}

static bool branch_taken(unsigned opcode, int64_t value)
{
    switch (opcode) {
    case K3_OP_BRZ:
        return value == 0;
    case K3_OP_BRNZ:
        return value != 0;
    case K3_OP_BRN:
        return value < 0;
    case K3_OP_BRP:
        return value > 0;
    default:
        return false;
    }
}

static k3_vm_status execute_instruction(k3_vm *vm, const bt_word *ins,
                                        k3_addr pc)
{
    if (!bt_valid(ins->t, K3_TRITS)) {
        return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
    }

    k3_isa_insn in;

    k3_isa_decode(ins, &in);

    if (!k3_isa_known(in.opcode)) {
        return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
    }
    if (!fields_valid(in.opcode, in.a, in.b, in.c)) {
        return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
    }

    switch (in.opcode) {
    case K3_OP_NOP:
        return K3_VM_RUNNING;

    case K3_OP_HALT:
        if (vm->mode == K3_MODE_USER) {
            return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
        }
        return set_halt(vm, pc);

    case K3_OP_MOV:
        vm->regs[in.a] = vm->regs[in.b];
        return K3_VM_RUNNING;

    case K3_OP_LDI:
        set_word_value(&vm->regs[in.a], in.imm);
        return K3_VM_RUNNING;

    case K3_OP_ADD: {
        bt_word result;
        if (bt_add(vm->regs[in.b].t, vm->regs[in.c].t, K3_TRITS,
                   result.t, 0) == BT_OVERFLOW) {
            return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
        }
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_ADDI: {
        bt_word imm = word_from_immediate(in.imm);
        bt_word result;
        if (bt_add(vm->regs[in.a].t, imm.t, K3_TRITS,
                   result.t, 0) == BT_OVERFLOW) {
            return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
        }
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_SUB: {
        bt_word result;
        if (bt_sub(vm->regs[in.b].t, vm->regs[in.c].t, K3_TRITS,
                   result.t, 0) == BT_OVERFLOW) {
            return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
        }
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_SUBI: {
        bt_word imm = word_from_immediate(in.imm);
        bt_word result;
        if (bt_sub(vm->regs[in.a].t, imm.t, K3_TRITS,
                   result.t, 0) == BT_OVERFLOW) {
            return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
        }
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_NEG:
        (void)bt_neg(vm->regs[in.b].t, K3_TRITS, vm->regs[in.a].t);
        return K3_VM_RUNNING;

    case K3_OP_MUL: {
        bt_word low;
        bt_word high;
        if (bt_mul(vm->regs[in.b].t, vm->regs[in.c].t, K3_TRITS,
                   low.t, high.t) == BT_OVERFLOW) {
            return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
        }
        vm->regs[in.a] = low;
        return K3_VM_RUNNING;
    }

    case K3_OP_CMP:
        set_word_value(&vm->regs[in.a],
                       bt_cmp(vm->regs[in.b].t, vm->regs[in.c].t, K3_TRITS));
        return K3_VM_RUNNING;

    case K3_OP_SHL: {
        int64_t amount = word_value(&vm->regs[in.c]);
        bt_word result;
        if (amount < 0 || amount > K3_TRITS - 1) {
            return set_trap(vm, K3_TRAP_SHIFT, 0, pc);
        }
        if (bt_shl(vm->regs[in.b].t, K3_TRITS, (size_t)amount,
                   result.t) == BT_OVERFLOW) {
            return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
        }
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_SHLI: {
        bt_word result;
        if (in.imm < 0 || in.imm > (int32_t)(K3_TRITS - 1)) {
            return set_trap(vm, K3_TRAP_SHIFT, 0, pc);
        }
        if (bt_shl(vm->regs[in.a].t, K3_TRITS, (size_t)in.imm,
                   result.t) == BT_OVERFLOW) {
            return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
        }
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_SHR: {
        int64_t amount = word_value(&vm->regs[in.c]);
        bt_word result;
        if (amount < 0 || amount > K3_TRITS - 1) {
            return set_trap(vm, K3_TRAP_SHIFT, 0, pc);
        }
        bt_shr(vm->regs[in.b].t, K3_TRITS, (size_t)amount, result.t);
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_SHRI: {
        int64_t amount = in.imm;
        bt_word result;
        if (amount < 0 || amount > K3_TRITS - 1) {
            return set_trap(vm, K3_TRAP_SHIFT, 0, pc);
        }
        bt_shr(vm->regs[in.a].t, K3_TRITS, (size_t)amount, result.t);
        vm->regs[in.a] = result;
        return K3_VM_RUNNING;
    }

    case K3_OP_LOAD:
    case K3_OP_STORE: {
        k3_addr address;
        if (!k3_address_from_value(word_value(&vm->regs[in.b]), &address))
            return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        if (in.opcode == K3_OP_LOAD) {
            bt_word value;
            if (!k3_vm_read(vm, address, K3_MEM_R, &value))
                return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
            vm->regs[in.a] = value;
        } else if (!k3_vm_write(vm, address, &vm->regs[in.a]))
            return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        return vm->status;
    }

    case K3_OP_LDT:
    case K3_OP_STT: {
        k3_addr address;
        if (in.imm < 0 || in.imm > 3)
            return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
        if (!k3_address_from_value(word_value(&vm->regs[in.b]), &address))
            return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        /* imm=0: legacy linear tryte pointer; imm=1..3: word pointer + slot. */
        uint64_t tryte_address = in.imm == 0 ? address : address * 3 + (uint64_t)(in.imm - 1);
        k3_addr word_address = tryte_address / 3;
        if (in.opcode == K3_OP_LDT) {
            bt_word value; k3_addr pa;
            if (!translate(vm, word_address, K3_MEM_R, true, &pa, &vm->fault) ||
                !k3_memory_read_physical(&vm->memory, pa, &value))
                return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
            set_word_value(&vm->regs[in.a], bt_word_tryte_value(&value, (unsigned)(tryte_address % 3)));
        } else {
            int64_t value = word_value(&vm->regs[in.a]);
            if (!bt_tryte_value_valid(value)) return set_trap(vm, K3_TRAP_OVERFLOW, 0, pc);
            if (!k3_vm_set_tryte(vm, tryte_address, (tryte_t)value))
                return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        }
        return vm->status;
    }

    case K3_OP_JMP: {
        k3_addr target;
        if (!k3_address_from_value(word_value(&vm->regs[in.a]), &target))
            return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        bt_word check;
        if (!k3_vm_read(vm, target, K3_MEM_X, &check))
            return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        vm->pc = target;
        return K3_VM_RUNNING;
    }

    case K3_OP_BRZ:
    case K3_OP_BRNZ:
    case K3_OP_BRN:
    case K3_OP_BRP:
        if (branch_taken(in.opcode, word_value(&vm->regs[in.a]))) {
            k3_addr target;
            bt_word check;
            if (!k3_address_add(pc, 1 + in.imm, &target)) {
                vm->fault = (k3_page_fault){.address = K3_ADDRESS_SPACE_WORDS,
                    .asid = vm->asid, .access = K3_MEM_X,
                    .user = vm->mode == K3_MODE_USER, .cause = K3_FAULT_ADDRESS};
                return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
            }
            if (!k3_vm_read(vm, target, K3_MEM_X, &check))
                return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
            vm->pc = target;
        }
        return K3_VM_RUNNING;

    case K3_OP_TRAP:
        if (vm->trap_vector >= 0) {
            return set_trap(vm, K3_TRAP_EXPLICIT, in.imm, pc);
        }
        if (vm->callbacks.on_syscall != NULL &&
            vm->callbacks.on_syscall(vm->callbacks.user, vm, in.imm)) {
            return vm->status;
        }
        return set_trap(vm, K3_TRAP_EXPLICIT, in.imm, pc);

    case K3_OP_LI: {
        bt_word literal;
        if (!k3_vm_read(vm, vm->pc, K3_MEM_X, &literal))
            return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        ++vm->pc;
        vm->regs[in.a] = literal;
        return K3_VM_RUNNING;
    }

    case K3_OP_CMPI: {
        bt_word imm = word_from_immediate(in.imm);
        set_word_value(&vm->regs[in.a],
                       bt_cmp(vm->regs[in.a].t, imm.t, K3_TRITS));
        return K3_VM_RUNNING;
    }

    case K3_OP_ERET: {
        if (vm->mode != K3_MODE_KERNEL || !vm->trap_context_valid) {
            return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
        }
        vm->trap_context_valid = false;
        if (vm->saved_stack_switched) {
            k3_addr stack;
            if (k3_address_from_value(bt_word_value(&vm->regs[7]), &stack)) vm->control.kernel_stack = stack;
            vm->regs[7] = vm->saved_user_stack;
            vm->saved_stack_switched = false;
        }
        vm->pc = vm->saved_pc;
        vm->mode = vm->saved_mode;
        vm->asid = vm->saved_asid;
        vm->active_irq = -1;
        vm->irq_enabled = vm->saved_irq_enabled;
        vm->trap_reason = K3_TRAP_NONE;
        vm->trap_code = 0;
        return K3_VM_RUNNING;
    }

    case K3_OP_SETVEC: {
        if (vm->mode != K3_MODE_KERNEL) {
            return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
        }
        k3_addr target;
        if (!k3_address_from_value(word_value(&vm->regs[in.a]), &target))
            return set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        vm->trap_vector = (int64_t)target;
        vm->trap_asid = vm->asid;
        return K3_VM_RUNNING;
    }

    default:
        return set_trap(vm, K3_TRAP_ILLEGAL, 0, pc);
    }
}

static const k3_device_range *device_at(const k3_vm *vm, k3_addr pa)
{
    for (size_t i = 0; i < vm->device_count; ++i)
        if (pa >= vm->devices[i].base && pa - vm->devices[i].base < vm->devices[i].count)
            return &vm->devices[i];
    return NULL;
}

static bool translate(const k3_vm *vm, k3_addr address, unsigned access,
                        bool ram_only, k3_addr *pa, k3_page_fault *fault)
{
    k3_page_fault detail;
    if (!k3_memory_translate(&vm->memory, vm->asid, address, access,
                            vm->mode == K3_MODE_USER, pa, &detail)) {
        if (fault) *fault = detail;
        return false;
    }
    if (vm->mode == K3_MODE_USER && (address < vm->user_base || address > vm->user_limit)) {
        detail.cause = K3_FAULT_PERMISSION;
        if (fault) *fault = detail;
        return false;
    }
    const k3_device_range *device = device_at(vm, *pa);
    if (device && (ram_only || (device->flags & access) != access ||
        (vm->mode == K3_MODE_USER && !(device->flags & K3_MEM_USER)))) {
        detail.cause = K3_FAULT_DEVICE;
        if (fault) *fault = detail;
        return false;
    }
    return true;
}

void k3_vm_reset(k3_vm *vm)
{
    for (size_t i = 0; i < K3_VM_REGISTER_COUNT; ++i) bt_word_zero(&vm->regs[i]);
    vm->pc = vm->last_pc = vm->stop_pc = vm->saved_pc = 0;
    vm->instruction_count = 0;
    vm->status = K3_VM_RUNNING; vm->trap_reason = K3_TRAP_NONE; vm->trap_code = 0;
    memset(&vm->fault, 0, sizeof(vm->fault));
    vm->mode = vm->saved_mode = K3_MODE_KERNEL;
    vm->asid = vm->saved_asid = vm->trap_asid = 0;
    vm->trap_context_valid = false; vm->saved_stack_switched = false;
    bt_word_zero(&vm->saved_user_stack);
    vm->saved_irq_enabled = 1; vm->trap_vector = -1;
    vm->irq_enabled = 1; vm->irq_pending = 0; vm->active_irq = -1;
    vm->timer = (k3_instruction_timer){0};
    vm->user_base = 0; vm->user_limit = K3_ADDRESS_MAX;
}

void k3_vm_init(k3_vm *vm, const k3_vm_callbacks *callbacks)
{
    memset(vm, 0, sizeof(*vm));
    k3_memory_init(&vm->memory);
    k3_vm_reset(vm);
    k3_vm_set_callbacks(vm, callbacks);
    bool ok = k3_memory_space(&vm->memory, 0);
    for (k3_addr a = 0; ok && a < K3_VM_MEMORY_WORDS; a += K3_PAGE_WORDS)
        ok = k3_memory_map(&vm->memory, 0, a, a, K3_MEM_RWX | K3_MEM_USER);
    if (!ok) {
        k3_memory_destroy(&vm->memory);
        vm->status = K3_VM_TRAPPED; vm->trap_reason = K3_TRAP_MEMORY;
        vm->fault.cause = K3_FAULT_LIMIT;
    }
}

void k3_vm_destroy(k3_vm *vm)
{
    if (vm) { k3_memory_destroy(&vm->memory); memset(vm, 0, sizeof(*vm)); }
}

void k3_vm_set_callbacks(k3_vm *vm, const k3_vm_callbacks *callbacks)
{
    if (callbacks) vm->callbacks = *callbacks;
    else memset(&vm->callbacks, 0, sizeof(vm->callbacks));
    if (vm->callbacks.on_mmio_read || vm->callbacks.on_mmio_write)
        (void)k3_vm_add_device(vm, K3_MMIO_BASE, K3_MMIO_WORDS, K3_MEM_R | K3_MEM_W);
}

bool k3_vm_add_device(k3_vm *vm, k3_addr base, k3_addr count, unsigned flags)
{
    if (!vm || vm->mode != K3_MODE_KERNEL || !count || !k3_address_range(base, count) ||
        vm->device_count >= K3_VM_MAX_DEVICES || (flags & ~(unsigned)(K3_MEM_R | K3_MEM_W | K3_MEM_USER))) return false;
    for (size_t i = 0; i < vm->device_count; ++i)
        if (base < vm->devices[i].base + vm->devices[i].count && vm->devices[i].base < base + count) return false;
    vm->devices[vm->device_count++] = (k3_device_range){base, count, flags};
    return true;
}

bool k3_vm_get_reg(const k3_vm *vm, uint8_t index, bt_word *out)
{
    if (!out || index >= K3_VM_REGISTER_COUNT) return false;
    *out = vm->regs[index]; return true;
}

bool k3_vm_set_reg(k3_vm *vm, uint8_t index, const bt_word *value)
{
    if (!value || index >= K3_VM_REGISTER_COUNT || !bt_valid(value->t, K3_TRITS)) return false;
    vm->regs[index] = *value; return true;
}

bool k3_vm_get_mem(const k3_vm *vm, k3_addr address, bt_word *out)
{
    k3_addr pa; k3_page_fault fault;
    return vm && out && translate(vm, address, K3_MEM_R, true, &pa, &fault) &&
        k3_memory_read_physical(&vm->memory, pa, out);
}

/* Common case for the interpreter. Device ranges can cover part of a
 * backed page, and the user window can change without an ASID change.
 * Leave faults, demand allocation and MMIO to the normal access paths. */
static bt_word *resident_ram(k3_vm *vm, k3_addr address, unsigned access)
{
    bool user = vm->mode == K3_MODE_USER;
    if (user && (address < vm->user_base || address > vm->user_limit)) return NULL;
    k3_addr pa;
    bt_word *word = k3_memory_resident(&vm->memory, vm->asid, address, access, user, &pa);
    return word && !device_at(vm, pa) ? word : NULL;
}

bool k3_vm_read(k3_vm *vm, k3_addr address, unsigned access, bt_word *out)
{
    k3_addr pa;
    if (!out) return false;
    bt_word *word = resident_ram(vm, address, access);
    if (word) {
        *out = *word;
        return true;
    }
    if (!translate(vm, address, access, false, &pa, &vm->fault)) return false;
    if (device_at(vm, pa)) {
        if (vm->control.enabled && pa >= vm->control.base && pa - vm->control.base < K3_CONTROL_WORDS) {
            if (k3_control_read(vm, pa, out)) return true;
            vm->fault = (k3_page_fault){.address = address, .physical = pa, .asid = vm->asid,
                .access = access, .user = vm->mode == K3_MODE_USER, .cause = K3_FAULT_DEVICE};
            return false;
        }
        if (access != K3_MEM_X && vm->callbacks.on_mmio_read &&
            vm->callbacks.on_mmio_read(vm->callbacks.user, vm, pa, out)) return true;
        vm->fault = (k3_page_fault){.address = address, .physical = pa,
            .asid = vm->asid, .access = access, .user = vm->mode == K3_MODE_USER,
            .cause = K3_FAULT_DEVICE}; return false;
    }
    return k3_memory_read_physical(&vm->memory, pa, out);
}

bool k3_vm_check(const k3_vm *vm, k3_addr base, size_t count, unsigned access)
{
    if (!vm || !k3_address_range(base, count)) return false;
    for (size_t i = 0; i < count; ++i) {
        k3_addr pa; k3_page_fault fault;
        if (!translate(vm, base + i, access, true, &pa, &fault)) return false;
    }
    return true;
}

bool k3_vm_check_user(const k3_vm *vm, k3_addr base, size_t count, unsigned access)
{
    if (!vm || !k3_address_range(base, count) || base < vm->user_base || base > vm->user_limit ||
        count > vm->user_limit - base + 1) return false;
    for (size_t i = 0; i < count; ++i) {
        k3_addr pa; k3_page_fault fault;
        if (!k3_memory_translate(&vm->memory, vm->asid, base + i, access, true, &pa, &fault) ||
            device_at(vm, pa)) return false;
    }
    return true;
}

bool k3_vm_set_mem(k3_vm *vm, k3_addr address, const bt_word *value)
{
    k3_addr pa;
    if (!vm || !value || !bt_valid(value->t, K3_TRITS) ||
        !translate(vm, address, K3_MEM_W, true, &pa, &vm->fault)) return false;
    if (!k3_memory_write(&vm->memory, vm->asid, address, value, 1, vm->mode == K3_MODE_USER)) {
        vm->fault = (k3_page_fault){.address = address, .physical = pa,
            .asid = vm->asid, .access = K3_MEM_W, .user = vm->mode == K3_MODE_USER,
            .cause = K3_FAULT_LIMIT}; return false;
    }
    return true;
}

bool k3_vm_write(k3_vm *vm, k3_addr address, const bt_word *value)
{
    k3_addr pa;
    if (!value || !bt_valid(value->t, K3_TRITS)) return false;
    bt_word *word = resident_ram(vm, address, K3_MEM_W);
    if (word) {
        *word = *value;
        return true;
    }
    if (!translate(vm, address, K3_MEM_W, false, &pa, &vm->fault)) return false;
    if (device_at(vm, pa)) {
        if (vm->control.enabled && pa >= vm->control.base && pa - vm->control.base < K3_CONTROL_WORDS)
            return k3_control_write(vm, pa, value);
        if (vm->callbacks.on_mmio_write &&
            vm->callbacks.on_mmio_write(vm->callbacks.user, vm, pa, value)) return true;
        vm->fault = (k3_page_fault){.address = address, .physical = pa,
            .asid = vm->asid, .access = K3_MEM_W, .user = vm->mode == K3_MODE_USER,
            .cause = K3_FAULT_DEVICE}; return false;
    }
    return k3_vm_set_mem(vm, address, value);
}

static bool check_dma(k3_vm *vm, k3_addr base, size_t count, unsigned access)
{
    if (!k3_address_range(base, count)) {
        vm->fault = (k3_page_fault){.address = base, .asid = vm->asid,
            .access = access, .user = vm->mode == K3_MODE_USER, .cause = K3_FAULT_ADDRESS};
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        k3_addr pa;
        if (!translate(vm, base + i, access, true, &pa, &vm->fault)) return false;
    }
    return true;
}

bool k3_vm_dma_read(k3_vm *vm, k3_addr base, bt_word *words, size_t count)
{
    if ((!words && count) || !check_dma(vm, base, count, K3_MEM_R)) return false;
    for (size_t i = 0; i < count; ++i) k3_vm_get_mem(vm, base + i, &words[i]);
    return true;
}

bool k3_vm_dma_write(k3_vm *vm, k3_addr base, const bt_word *words, size_t count)
{
    if ((!words && count) || !check_dma(vm, base, count, K3_MEM_W)) return false;
    if (!k3_memory_write(&vm->memory, vm->asid, base, words, count, vm->mode == K3_MODE_USER)) {
        vm->fault = (k3_page_fault){.address = base, .asid = vm->asid,
            .access = K3_MEM_W, .user = vm->mode == K3_MODE_USER, .cause = K3_FAULT_LIMIT};
        return false;
    }
    return true;
}

bool k3_vm_load(k3_vm *vm, const bt_word *words, size_t count, k3_addr base)
{
    if (!vm || vm->mode != K3_MODE_KERNEL || (!words && count) || !k3_address_range(base, count)) return false;
    for (size_t i = 0; i < count; ++i) {
        k3_addr pa; k3_page_fault fault;
        if (!k3_memory_translate(&vm->memory, vm->asid, base + i, K3_MEM_W, false, &pa, &fault)) {
            if (fault.cause != K3_FAULT_UNMAPPED) return false;
            pa = base + i;
        }
        if (device_at(vm, pa)) return false;
    }
    return k3_memory_load(&vm->memory, vm->asid, base, words, count);
}

bool k3_vm_get_tryte(const k3_vm *vm, uint64_t address, tryte_t *out)
{
    bt_word word;
    if (!out || address / 3 > K3_ADDRESS_MAX || !k3_vm_get_mem(vm, address / 3, &word)) return false;
    *out = (tryte_t)bt_word_tryte_value(&word, (unsigned)(address % 3)); return true;
}

bool k3_vm_set_tryte(k3_vm *vm, uint64_t address, tryte_t value)
{
    k3_addr pa; bt_word word;
    if (!bt_tryte_value_valid(value) ||
        !translate(vm, address / 3, K3_MEM_W, true, &pa, &vm->fault) ||
        !k3_memory_read_physical(&vm->memory, pa, &word)) return false;
    bt_word_set_tryte_value(&word, (unsigned)(address % 3), value);
    return k3_vm_set_mem(vm, address / 3, &word);
}

bool k3_vm_create_space(k3_vm *vm, uint32_t asid)
{ return vm && asid != UINT32_MAX && vm->mode == K3_MODE_KERNEL && k3_memory_space(&vm->memory, asid); }
bool k3_vm_switch_space(k3_vm *vm, uint32_t asid)
{
    if (!vm || asid == UINT32_MAX || vm->mode != K3_MODE_KERNEL || !k3_memory_has_space(&vm->memory, asid)) return false;
    vm->asid = asid; return true;
}
bool k3_vm_drop_space(k3_vm *vm, uint32_t asid)
{ return vm && vm->mode == K3_MODE_KERNEL && asid != 0 && asid != vm->asid &&
    (!vm->trap_context_valid || asid != vm->saved_asid) && k3_memory_drop_space(&vm->memory, asid); }
bool k3_vm_map_page(k3_vm *vm, uint32_t asid, k3_addr va, k3_addr pa, unsigned flags)
{ return vm && vm->mode == K3_MODE_KERNEL && k3_memory_map(&vm->memory, asid, va, pa, flags); }
bool k3_vm_unmap_page(k3_vm *vm, uint32_t asid, k3_addr va)
{ return vm && vm->mode == K3_MODE_KERNEL && k3_memory_unmap(&vm->memory, asid, va); }
bool k3_vm_protect_page(k3_vm *vm, uint32_t asid, k3_addr va, unsigned flags)
{ return vm && vm->mode == K3_MODE_KERNEL && k3_memory_protect(&vm->memory, asid, va, flags); }
bool k3_vm_set_memory_limit(k3_vm *vm, size_t bytes)
{ return vm && vm->mode == K3_MODE_KERNEL && k3_memory_limit(&vm->memory, bytes); }
size_t k3_vm_memory_words(const k3_vm *vm)
{ return vm ? k3_memory_mapped_words(&vm->memory, vm->asid) : 0; }

k3_addr k3_vm_pc(const k3_vm *vm)
{
    return vm->pc;
}

bool k3_vm_set_pc(k3_vm *vm, k3_addr pc)
{
    k3_addr pa; k3_page_fault fault;
    if (!translate(vm, pc, K3_MEM_X, true, &pa, &fault)) return false;
    vm->pc = pc;
    return true;
}

k3_vm_status k3_vm_get_status(const k3_vm *vm)
{
    return vm->status;
}

k3_trap_reason k3_vm_trap_reason(const k3_vm *vm)
{
    return vm->trap_reason;
}

int32_t k3_vm_trap_code(const k3_vm *vm)
{
    return vm->trap_code;
}

k3_addr k3_vm_stop_pc(const k3_vm *vm)
{
    return vm->stop_pc;
}

k3_addr k3_vm_last_pc(const k3_vm *vm)
{
    return vm->last_pc;
}

uint64_t k3_vm_instruction_count(const k3_vm *vm)
{
    return vm->instruction_count;
}

k3_vm_status k3_vm_step(k3_vm *vm)
{
    if (vm->status != K3_VM_RUNNING) {
        return vm->status;
    }

    /* Check for pending hardware interrupts if enabled and vector is set */
    if (!vm->trap_context_valid && vm->irq_enabled && vm->irq_pending != 0 &&
        vm->trap_vector >= 0 && vm->trap_vector <= (int64_t)K3_VM_MAX_ADDRESS) {
        for (uint8_t line = 0; line < 8; ++line) {
            if (vm->irq_pending & (1u << line)) {
                vm->irq_pending &= (uint8_t)~(1u << line);
                vm->saved_pc = vm->pc;
                vm->saved_mode = vm->mode;
                enter_kernel_stack(vm);
                vm->saved_asid = vm->asid;
                vm->asid = vm->trap_asid;
                vm->trap_context_valid = true;
                vm->saved_irq_enabled = vm->irq_enabled;
                vm->mode = K3_MODE_KERNEL;
                vm->active_irq = (int8_t)line;
                vm->trap_reason = K3_TRAP_INTERRUPT;
                vm->trap_code = line;
                vm->stop_pc = vm->saved_pc;
                vm->irq_enabled = 0;
                vm->pc = (k3_addr)vm->trap_vector;
                break;
            }
        }
    }

    k3_addr pc = vm->pc;
    bt_word instruction;
    if (!k3_vm_read(vm, pc, K3_MEM_X, &instruction)) {
        k3_vm_status status = set_trap(vm, K3_TRAP_MEMORY, 0, pc);
        if (status != K3_VM_RUNNING) notify_stop(vm);
        return status;
    }

    vm->last_pc = pc;
    vm->pc = (k3_addr)(pc + 1);
    ++vm->instruction_count;

    k3_vm_status status = execute_instruction(vm, &instruction, pc);

    /* Tick after the fetched instruction, including the enabling STORE and
     * handler instructions. Unfetched page faults consume no timer tick. IRQ
     * delivery happens at the next step boundary and pending ticks coalesce. */
    if (status == K3_VM_RUNNING && vm->timer.enabled && vm->timer.interval) {
        if (vm->timer.remaining > 0) --vm->timer.remaining;
        if (vm->timer.remaining == 0) {
            k3_vm_raise_irq(vm, 0);
            vm->timer.remaining = vm->timer.interval;
        }
    }

    notify_step(vm);
    if (status != K3_VM_RUNNING) {
        notify_stop(vm);
    }
    return status;
}

k3_vm_status k3_vm_run(k3_vm *vm, uint64_t max_steps, uint64_t *executed)
{
    uint64_t before = vm->instruction_count;

    if (executed != NULL) {
        *executed = 0;
    }
    if (vm->status != K3_VM_RUNNING) {
        return vm->status;
    }

    while (vm->instruction_count - before < max_steps &&
           vm->status == K3_VM_RUNNING) {
        (void)k3_vm_step(vm);
    }

    if (executed != NULL) {
        *executed = vm->instruction_count - before;
    }
    return vm->status;
}

void k3_vm_set_trap_vector(k3_vm *vm, int64_t addr)
{
    if (vm && vm->mode == K3_MODE_KERNEL && addr >= -1 && addr <= (int64_t)K3_ADDRESS_MAX) {
        vm->trap_vector = addr; vm->trap_asid = vm->asid;
    }
}

int64_t k3_vm_get_trap_vector(const k3_vm *vm)
{
    return vm ? vm->trap_vector : -1;
}

void k3_vm_set_mode(k3_vm *vm, k3_vm_mode mode)
{
    if (vm != NULL) vm->mode = mode;
}

k3_vm_mode k3_vm_get_mode(const k3_vm *vm)
{
    return vm ? vm->mode : K3_MODE_KERNEL;
}

k3_addr k3_vm_get_saved_pc(const k3_vm *vm)
{
    return vm ? vm->saved_pc : 0;
}

void k3_vm_raise_irq(k3_vm *vm, uint8_t irq_line)
{
    if (vm != NULL && irq_line < 8) {
        vm->irq_pending |= (uint8_t)(1u << irq_line);
    }
}

void k3_vm_clear_irq(k3_vm *vm, uint8_t irq_line)
{
    if (vm != NULL && irq_line < 8) {
        vm->irq_pending &= (uint8_t)~(1u << irq_line);
    }
}

void k3_vm_enable_irq(k3_vm *vm, bool enable)
{
    if (vm != NULL) {
        vm->irq_enabled = enable ? 1 : 0;
    }
}

bool k3_vm_irq_enabled(const k3_vm *vm)
{
    return vm != NULL && vm->irq_enabled != 0;
}

uint8_t k3_vm_pending_irqs(const k3_vm *vm)
{
    return vm != NULL ? vm->irq_pending : 0;
}

int8_t k3_vm_active_irq(const k3_vm *vm)
{
    return vm != NULL ? vm->active_irq : -1;
}

void k3_vm_set_user_bounds(k3_vm *vm, k3_addr base, k3_addr limit)
{
    if (vm != NULL && vm->mode == K3_MODE_KERNEL && base <= limit && limit <= K3_ADDRESS_MAX) {
        vm->user_base = base;
        vm->user_limit = limit;
    }
}

void k3_vm_get_user_bounds(const k3_vm *vm, k3_addr *base, k3_addr *limit)
{
    if (base != NULL) *base = vm ? vm->user_base : 0;
    if (limit != NULL) *limit = vm ? vm->user_limit : K3_VM_MAX_ADDRESS;
}

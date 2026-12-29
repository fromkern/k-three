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

static bool decode_instruction(const bt_word *ins, k3_isa_insn *in)
{
    if (!bt_valid(ins->t, K3_TRITS)) return false;
    k3_isa_decode(ins, in);
    return k3_isa_known(in->opcode) && fields_valid(in->opcode, in->a, in->b, in->c);
}

static k3_vm_status execute_instruction(k3_vm *vm, const bt_word *ins,
                                        k3_addr pc)
{
    k3_isa_insn in;
    if (!decode_instruction(ins, &in)) {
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

static bool irq_due(const k3_vm *vm)
{
    return !vm->trap_context_valid && vm->irq_enabled && vm->irq_pending != 0 &&
           vm->trap_vector >= 0 && vm->trap_vector <= (int64_t)K3_VM_MAX_ADDRESS;
}

/* Call only for fetched, running instructions, up to the next expiry.
 * The enabling STORE counts. A zero countdown expires on the next tick. */
static void tick(k3_vm *vm, uint64_t count)
{
    if (!vm->timer.enabled || !vm->timer.interval) return;
    if (vm->timer.remaining > count) {
        vm->timer.remaining -= count;
    } else {
        k3_vm_raise_irq(vm, 0);
        vm->timer.remaining = vm->timer.interval;
    }
}

k3_vm_status k3_vm_step(k3_vm *vm)
{
    if (vm->status != K3_VM_RUNNING) {
        return vm->status;
    }

    /* Check for pending hardware interrupts if enabled and vector is set */
    if (irq_due(vm)) {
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
    if (status == K3_VM_RUNNING) tick(vm, 1);

    notify_step(vm);
    if (status != K3_VM_RUNNING) {
        notify_stop(vm);
    }
    return status;
}

/* A decode cache stores no guest pointers. The complete instruction must
 * still match after a store, DMA, address-space change or page replacement.
 * A literal following LI is data and is read afresh on every execution. */
#define DECODE_SLOTS 16384
#define VALUE_SLOTS 1024
#define DATA_PAGES 16
typedef struct {
    bt_word source;
    uint8_t valid, op, a, b, c;
    int32_t imm;
} decoded_cell;

typedef struct {
    bt_word source;
    bool valid;
    int64_t value;
} decoded_value;

typedef struct {
    decoded_value values[VALUE_SLOTS];
    trit_t group[729][6];
    decoded_cell code[DECODE_SLOTS];
    int64_t power[K3_TRITS], left_max[K3_TRITS];
} run_cache;

/* LOAD and LI must see writes through any alias. The slot number is only
 * a hint; accept it only when every trit in the backing word matches. */
static inline bool read_value(run_cache *cache, k3_addr address, const bt_word *word,
                              int64_t *out)
{
    decoded_value *slot = &cache->values[address % VALUE_SLOTS];
    if (!slot->valid || memcmp(word, &slot->source, sizeof(*word))) {
        int64_t value;
        if (!bt_word_to_i64(word, &value)) return false;
        slot->source = *word;
        slot->value = value;
        slot->valid = true;
    }
    *out = slot->value;
    return true;
}

static bool fill_decode(decoded_cell *cell, const bt_word *source)
{
    k3_isa_insn in;
    if (!decode_instruction(source, &in)) return false;
    cell->source = *source;
    cell->op = (uint8_t)in.opcode;
    cell->a = (uint8_t)in.a;
    cell->b = (uint8_t)in.b;
    cell->c = (uint8_t)in.c;
    cell->imm = (int32_t)in.imm;
    cell->valid = 1;
    return true;
}

/* This pointer lives only within an uninterrupted run of plain RAM
 * instructions. Check the whole page including partial physical devices.
 * A page clipped by a user bound or device goes through individual checks. */
static bt_word *whole_page(k3_vm *vm, k3_addr base, unsigned access)
{
    bool user = vm->mode == K3_MODE_USER;
    k3_addr pa;
    if (base > K3_ADDRESS_MAX || (user &&
        (base < vm->user_base || base + K3_PAGE_WORDS - 1 > vm->user_limit))) return NULL;
    bt_word *page = k3_memory_resident(&vm->memory, vm->asid, base, access, user, &pa);
    if (!page) return NULL;
    for (size_t i = 0; i < vm->device_count; ++i) {
        const k3_device_range *d = &vm->devices[i];
        if (pa < d->base + d->count && d->base < pa + K3_PAGE_WORDS) return NULL;
    }
    return page;
}

/* Expand a checked value in four 6-trit groups and a final triplet.
 * The 3^6 table holds every possible group in balanced digit order. */
static inline void expand_word(const run_cache *cache, int64_t value, bt_word *out)
{
    uint64_t digits = (uint64_t)(value + K3_WORD_MAX);
    for (unsigned i = 0; i < 24; i += 6) {
        memcpy(out->t + i, cache->group[digits % 729], 6);
        digits /= 729;
    }
    memcpy(out->t + 24, cache->group[digits], 3);
}

typedef struct {
    k3_addr base;
    bt_word *words;
} data_page;

/* Between observable boundaries cache the exact mathematical values of
 * the eight balanced words. Even the sum of two signed T27 values fits
 * in int64_t. No host wrap or bit shifts define guest arithmetic.
 * Every store materializes all 27 trits immediately. Before any callback,
 * MMIO, trap, IRQ, or uncommon instruction, publish the completed prefix
 * and let k3_vm_step handle the next instruction from its original PC. */
static uint64_t run_slice(k3_vm *vm, run_cache *cache, uint64_t limit,
                          const volatile sig_atomic_t *stop)
{
    int64_t regs[K3_VM_REGISTER_COUNT];
    for (unsigned i = 0; i < K3_VM_REGISTER_COUNT; i++)
        if (!bt_word_to_i64(&vm->regs[i], &regs[i])) return 0;

    k3_addr pc = vm->pc, last = pc, base = pc - pc % K3_PAGE_WORDS;
    bt_word *page = whole_page(vm, base, K3_MEM_X);
    if (!page) return 0;
    /* Read and write permissions are independent. No page pointer
     * survives a switch to the single-step engine. */
    data_page data[2][DATA_PAGES] = {0};
    uint64_t done = 0;
    while (done < limit && !(stop && *stop)) {
        if (pc - base >= K3_PAGE_WORDS) {
            base = pc - pc % K3_PAGE_WORDS;
            page = whole_page(vm, base, K3_MEM_X);
            if (!page) break;
        }
        const bt_word *source = &page[pc - base];
        decoded_cell *in = &cache->code[pc % DECODE_SLOTS];
        if (!in->valid || memcmp(source, &in->source, sizeof(*source))) {
            if (!fill_decode(in, source)) break;
        }
        k3_addr next = pc + 1;
        const unsigned a = in->a, b = in->b, c = in->c;
        int64_t value;
        switch (in->op) {
        case K3_OP_NOP: break;
        case K3_OP_MOV: regs[a] = regs[b]; break;
        case K3_OP_LDI: regs[a] = in->imm; break;
        case K3_OP_NEG: regs[a] = -regs[b]; break;
        case K3_OP_ADD: value = regs[b] + regs[c]; goto checked;
        case K3_OP_ADDI: value = regs[a] + in->imm; goto checked;
        case K3_OP_SUB: value = regs[b] - regs[c]; goto checked;
        case K3_OP_SUBI: value = regs[a] - in->imm;
        checked:
            if (value < K3_WORD_MIN || value > K3_WORD_MAX) goto publish;
            regs[a] = value;
            break;
        case K3_OP_MUL: {
            /* A full product can span 54 trits. Leave that calculation
             * to the same balanced multiplier as the reference step. */
            bt_word x, y, low, high;
            bt_word_set_value(&x, regs[b]);
            bt_word_set_value(&y, regs[c]);
            if (bt_mul(x.t, y.t, K3_TRITS, low.t, high.t) == BT_OVERFLOW) goto publish;
            regs[a] = bt_word_value(&low);
            break;
        }
        case K3_OP_SHL:
        case K3_OP_SHLI:
        case K3_OP_SHR:
        case K3_OP_SHRI: {
            bool immediate = in->op == K3_OP_SHLI || in->op == K3_OP_SHRI;
            int64_t n = immediate ? in->imm : regs[c];
            if (n < 0 || n >= K3_TRITS) goto publish;
            value = immediate ? regs[a] : regs[b];
            int64_t scale = cache->power[n];
            if (in->op == K3_OP_SHL || in->op == K3_OP_SHLI) {
                int64_t bound = cache->left_max[n];
                if (value < -bound || value > bound) goto publish;
                regs[a] = value * scale;
            } else {
                /* Dropping n balanced digits rounds to the nearest
                 * multiple of 3^n. The radix is odd, so there is no tie. */
                int64_t half = scale / 2;
                regs[a] = (value + (value < 0 ? -half : half)) / scale;
            }
            break;
        }
        case K3_OP_CMP:
            regs[a] = (regs[b] > regs[c]) - (regs[b] < regs[c]);
            break;
        case K3_OP_CMPI:
            regs[a] = (regs[a] > in->imm) - (regs[a] < in->imm);
            break;
        case K3_OP_LI:
            if (next - base >= K3_PAGE_WORDS ||
                !read_value(cache, next, &page[next - base], &value)) goto publish;
            regs[a] = value;
            next++;
            break;
        case K3_OP_LOAD:
        case K3_OP_STORE: {
            k3_addr address;
            if (!k3_address_from_value(regs[b], &address)) goto publish;
            bool write = in->op == K3_OP_STORE;
            uint64_t vpn = address / K3_PAGE_WORDS;
            data_page *slot = &data[write][vpn % DATA_PAGES];
            if (!slot->words || address - slot->base >= K3_PAGE_WORDS) {
                slot->base = vpn * K3_PAGE_WORDS;
                slot->words = whole_page(vm, slot->base, write ? K3_MEM_W : K3_MEM_R);
                if (!slot->words) goto publish;
            }
            bt_word *word = slot->words + (address - slot->base);
            if (write) {
                expand_word(cache, regs[a], word);
                decoded_value *saved = &cache->values[address % VALUE_SLOTS];
                saved->source = *word;
                saved->value = regs[a];
                saved->valid = true;
            } else {
                if (!read_value(cache, address, word, &value)) goto publish;
                regs[a] = value;
            }
            break;
        }
        case K3_OP_BRZ:
        case K3_OP_BRNZ:
        case K3_OP_BRN:
        case K3_OP_BRP:
            if (!branch_taken(in->op, regs[a])) break;
            if (!k3_address_add(pc, 1 + in->imm, &next)) goto publish;
            goto transfer;
        case K3_OP_JMP:
            if (!k3_address_from_value(regs[a], &next)) goto publish;
        transfer:
            /* A failing transfer traps at the branch, not the next fetch. */
            if (next - base >= K3_PAGE_WORDS) {
                base = next - next % K3_PAGE_WORDS;
                page = whole_page(vm, base, K3_MEM_X);
                if (!page) goto publish;
            }
            break;
        default:
            goto publish;
        }
        last = pc;
        pc = next;
        ++done;
    }
publish:
    if (done) {
        for (unsigned i = 0; i < K3_VM_REGISTER_COUNT; i++)
            expand_word(cache, regs[i], &vm->regs[i]);
        vm->pc = pc;
        vm->last_pc = last;
        vm->instruction_count += done;
        tick(vm, done);
    }
    return done;
}

static k3_vm_status run_until(k3_vm *vm, uint64_t remaining, uint64_t *executed,
                              const volatile sig_atomic_t *stop)
{
    uint64_t before = vm->instruction_count;
    run_cache *cache = NULL;
    /* This is optional interpreter scratch, never guest memory. Single
     * steps, observers, small budgets and allocation failure use the
     * reference engine. */
    if (remaining >= 64 && !vm->callbacks.on_step && vm->status == K3_VM_RUNNING)
        cache = calloc(1, sizeof(*cache));
    if (cache) {
        for (int i = 0; i < 729; ++i)
            bt_from_i64(i - 364, cache->group[i], 6);
        int64_t scale = 1;
        for (unsigned i = 0; i < K3_TRITS; i++, scale *= 3) {
            cache->power[i] = scale;
            cache->left_max[i] = K3_WORD_MAX / scale;
        }
    }
    while (remaining && vm->status == K3_VM_RUNNING && !(stop && *stop)) {
        if (cache && !vm->callbacks.on_step && !irq_due(vm)) {
            uint64_t limit = remaining;
            if (vm->timer.enabled && vm->timer.interval && vm->timer.remaining < limit)
                limit = vm->timer.remaining ? vm->timer.remaining : 1;
            uint64_t completed = run_slice(vm, cache, limit, stop);
            remaining -= completed;
            if (completed == limit || (stop && *stop)) continue;
        }
        uint64_t previous = vm->instruction_count;
        k3_vm_step(vm);
        if (stop || vm->instruction_count != previous) --remaining;
    }
    free(cache);
    if (executed) *executed = vm->instruction_count - before;
    return vm->status;
}

k3_vm_status k3_vm_run(k3_vm *vm, uint64_t max_steps, uint64_t *executed)
{
    return run_until(vm, max_steps, executed, NULL);
}

k3_vm_status k3_vm_run_terminal(k3_vm *vm, uint64_t max_steps, uint64_t *executed,
                                const volatile sig_atomic_t *stop)
{
    const volatile sig_atomic_t uninterrupted = 0;
    return run_until(vm, max_steps, executed, stop ? stop : &uninterrupted);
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

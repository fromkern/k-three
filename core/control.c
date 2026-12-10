#include "control.h"

static bool pointer_value(k3_addr a, int64_t *v)
{ return k3_address_to_value(a, v); }

bool k3_vm_enable_control(k3_vm *vm, k3_addr base)
{
    if (!vm || vm->mode != K3_MODE_KERNEL || vm->asid != 0 || vm->control.enabled ||
        base % K3_PAGE_WORDS || !k3_address_range(base, K3_PAGE_WORDS) ||
        vm->device_count == K3_VM_MAX_DEVICES) return false;
    for (size_t i = 0; i < vm->device_count; ++i)
        if (base < vm->devices[i].base + vm->devices[i].count &&
            vm->devices[i].base < base + K3_CONTROL_WORDS) return false;
    if (!k3_vm_map_page(vm, 0, base, base, K3_MEM_R | K3_MEM_W)) return false;
    if (!k3_vm_add_device(vm, base, K3_CONTROL_WORDS, K3_MEM_R | K3_MEM_W)) {
        k3_vm_unmap_page(vm, 0, base); return false;
    }
    vm->control = (k3_control_state){.enabled = true, .base = base,
        .limit = vm->memory.limit};
    return true;
}

bool k3_control_read(k3_vm *vm, k3_addr physical, bt_word *out)
{
    if (!vm || vm->mode != K3_MODE_KERNEL || !out || !vm->control.enabled ||
        physical < vm->control.base || physical - vm->control.base >= K3_CONTROL_WORDS) return false;
    k3_control_state *c = &vm->control;
    int64_t value = 0;
    switch (physical - c->base) {
    case K3_CTL_COMMAND: break;
    case K3_CTL_ASID: value = c->asid; break;
    case K3_CTL_VA: pointer_value(c->va, &value); break;
    case K3_CTL_PA: pointer_value(c->pa, &value); break;
    case K3_CTL_FLAGS: value = c->flags; break;
    case K3_CTL_STATUS: value = c->status; break;
    case K3_CTL_FAULT_ADDR:
        if (!pointer_value(vm->fault.address, &value)) value = 0;
        break;
    case K3_CTL_FAULT_ACCESS: value = vm->fault.access; break;
    case K3_CTL_FAULT_CAUSE: value = vm->fault.cause; break;
    case K3_CTL_TRAP_CODE: value = vm->trap_code; break;
    case K3_CTL_TRAP_REASON: value = vm->trap_reason; break;
    case K3_CTL_SAVED_PC:
        if (!pointer_value(vm->saved_pc, &value)) value = 0;
        break;
    case K3_CTL_SAVED_ASID: value = vm->saved_asid; break;
    case K3_CTL_SAVED_MODE: value = vm->saved_mode; break;
    case K3_CTL_VECTOR:
        if (vm->trap_vector >= 0) pointer_value((k3_addr)vm->trap_vector, &value);
        break;
    case K3_CTL_VECTOR_ENABLE: value = vm->trap_vector >= 0; break;
    case K3_CTL_FAULT_ASID: value = vm->fault.asid; break;
    case K3_CTL_IRQ_ENABLE: value = vm->irq_enabled; break;
    case K3_CTL_USER_ENTRY: pointer_value(c->user_entry, &value); break;
    case K3_CTL_USER_STACK: pointer_value(c->user_stack, &value); break;
    case K3_CTL_LIMIT: value = (int64_t)c->limit; break;
    case K3_CTL_CURRENT_ASID: value = vm->asid; break;
    case K3_CTL_CURRENT_MODE: value = vm->mode; break;
    case K3_CTL_BYTES: value = (int64_t)vm->memory.bytes; break;
    case K3_CTL_FRAMES: value = (int64_t)vm->memory.frame_count; break;
    case K3_CTL_FAULT_ADDR_VALID: value = vm->fault.address <= K3_ADDRESS_MAX; break;
    case K3_CTL_KERNEL_STACK: pointer_value(c->kernel_stack, &value); break;
    case K3_CTL_SAVED_SP: value = bt_word_value(&vm->saved_user_stack); break;
    case K3_CTL_STACK_ENABLE: value = c->stack_switch; break;
    case K3_CTL_ACTIVE_IRQ: value = vm->active_irq; break;
    case K3_CTL_PENDING_IRQS: value = vm->irq_pending; break;
    case K3_CTL_TRAP_VALID: value = vm->trap_context_valid; break;
    default: return false;
    }
    return bt_word_from_i64(value, out);
}

static bool valid_kernel_stack(k3_vm *vm, k3_addr stack)
{
    int64_t encoded; unsigned flags;
    k3_addr physical; k3_page_fault fault;
    k3_addr destination = stack ? stack - 1 : K3_ADDRESS_MAX;
    if (!pointer_value(stack, &encoded) || encoded == K3_WORD_MIN ||
        !k3_memory_page_flags(&vm->memory, vm->trap_asid, destination, &flags) ||
        !(flags & K3_MEM_W) || (flags & K3_MEM_USER) ||
        !k3_memory_translate(&vm->memory, vm->trap_asid, destination, K3_MEM_W,
                             false, &physical, &fault)) return false;
    for (size_t i = 0; i < vm->device_count; ++i)
        if (physical >= vm->devices[i].base &&
            physical - vm->devices[i].base < vm->devices[i].count) return false;
    return true;
}

static bool command(k3_vm *vm, int64_t cmd)
{
    k3_control_state *c = &vm->control;
    switch (cmd) {
    case K3_CTL_MAP: return k3_vm_map_page(vm, c->asid, c->va, c->pa, c->flags);
    case K3_CTL_UNMAP: return k3_vm_unmap_page(vm, c->asid, c->va);
    case K3_CTL_PROTECT: return k3_vm_protect_page(vm, c->asid, c->va, c->flags);
    case K3_CTL_CREATE: return k3_vm_create_space(vm, c->asid);
    case K3_CTL_DROP: return k3_vm_drop_space(vm, c->asid);
    case K3_CTL_SWITCH: {
        k3_addr physical; k3_page_fault fault;
        if (!k3_memory_translate(&vm->memory, c->asid, vm->pc, K3_MEM_X, false, &physical, &fault)) return false;
        for (size_t i = 0; i < vm->device_count; ++i)
            if (physical >= vm->devices[i].base && physical - vm->devices[i].base < vm->devices[i].count) return false;
        return k3_vm_switch_space(vm, c->asid);
    }
    case K3_CTL_ENTER_USER: {
        if (vm->trap_context_valid || (c->stack_switch && !valid_kernel_stack(vm, c->kernel_stack))) return false;
        int64_t sp_value;
        if (!pointer_value(c->user_stack, &sp_value) || sp_value == K3_WORD_MIN) return false;
        k3_addr first_stack = c->user_stack ? c->user_stack - 1 : K3_ADDRESS_MAX;
        if (!k3_vm_check_user(vm, c->user_entry, 1, K3_MEM_X) ||
            !k3_vm_check_user(vm, first_stack, 1, K3_MEM_W)) return false;
        bt_word_set_value(&vm->regs[7], sp_value);
        vm->pc = c->user_entry;
        vm->mode = K3_MODE_USER;
        return true;
    }
    case K3_CTL_SET_LIMIT: return k3_vm_set_memory_limit(vm, c->limit);
    case K3_CTL_TRANSLATE_RAM: {
        unsigned access = c->flags & K3_MEM_RWX;
        k3_addr physical; k3_page_fault fault;
        if (!access || (c->flags & ~(K3_MEM_RWX | K3_MEM_USER)) ||
            ((c->flags & K3_MEM_USER) && (c->va < vm->user_base || c->va > vm->user_limit)) ||
            !k3_memory_translate(&vm->memory, c->asid, c->va, access,
                                 (c->flags & K3_MEM_USER) != 0, &physical, &fault)) return false;
        for (size_t i = 0; i < vm->device_count; ++i)
            if (physical >= vm->devices[i].base &&
                physical - vm->devices[i].base < vm->devices[i].count) return false;
        c->pa = physical;
        return true;
    }
    default: return false;
    }
}

bool k3_control_write(k3_vm *vm, k3_addr physical, const bt_word *word)
{
    int64_t value;
    if (!vm || vm->mode != K3_MODE_KERNEL || !word || !vm->control.enabled ||
        physical < vm->control.base || physical - vm->control.base >= K3_CONTROL_WORDS ||
        !bt_word_to_i64(word, &value)) return false;
    k3_control_state *c = &vm->control;
    bool ok = true;
    switch (physical - c->base) {
    case K3_CTL_COMMAND: ok = command(vm, value); break;
    case K3_CTL_ASID:
        ok = value >= 0 && (uint64_t)value < UINT32_MAX;
        if (ok) c->asid = (uint32_t)value;
        break;
    case K3_CTL_VA: ok = k3_address_from_value(value, &c->va); break;
    case K3_CTL_PA: ok = k3_address_from_value(value, &c->pa); break;
    case K3_CTL_FLAGS:
        ok = value >= 0 && (value & ~(int64_t)(K3_MEM_RWX | K3_MEM_USER)) == 0;
        if (ok) c->flags = (unsigned)value;
        break;
    case K3_CTL_USER_ENTRY: ok = k3_address_from_value(value, &c->user_entry); break;
    case K3_CTL_USER_STACK: ok = k3_address_from_value(value, &c->user_stack); break;
    case K3_CTL_LIMIT:
        ok = value >= 0 && (uint64_t)value <= SIZE_MAX;
        if (ok) c->limit = (size_t)value;
        break;
    case K3_CTL_KERNEL_STACK: {
        k3_addr address;
        ok = k3_address_from_value(value, &address) && valid_kernel_stack(vm, address);
        if (ok) { c->kernel_stack = address; c->stack_switch = true; }
        break;
    }
    case K3_CTL_SAVED_SP:
        ok = vm->trap_context_valid && vm->saved_stack_switched;
        if (ok) vm->saved_user_stack = *word;
        break;
    case K3_CTL_STACK_ENABLE:
        ok = value == 0 || (value == 1 && valid_kernel_stack(vm, c->kernel_stack));
        if (ok) c->stack_switch = value != 0;
        break;
    case K3_CTL_SAVED_PC:
        ok = vm->trap_context_valid && k3_address_from_value(value, &vm->saved_pc);
        break;
    case K3_CTL_SAVED_ASID:
        ok = vm->trap_context_valid && value >= 0 && (uint64_t)value < UINT32_MAX &&
            k3_memory_has_space(&vm->memory, (uint32_t)value);
        if (ok) vm->saved_asid = (uint32_t)value;
        break;
    case K3_CTL_SAVED_MODE:
        ok = vm->trap_context_valid && (value == K3_MODE_KERNEL || value == K3_MODE_USER);
        if (ok) vm->saved_mode = (k3_vm_mode)value;
        break;
    case K3_CTL_VECTOR: {
        k3_addr address;
        ok = k3_address_from_value(value, &address);
        if (ok) k3_vm_set_trap_vector(vm, (int64_t)address);
        break;
    }
    case K3_CTL_VECTOR_ENABLE:
        ok = value == 0 || (value == 1 && vm->trap_vector >= 0);
        if (ok && value == 0) k3_vm_set_trap_vector(vm, -1);
        break;
    case K3_CTL_IRQ_ENABLE:
        ok = value == 0 || value == 1;
        if (ok) k3_vm_enable_irq(vm, value != 0);
        break;
    default: ok = false; break;
    }
    c->status = ok ? 0 : -1;
    /* Invalid commands/register writes report status; protected accesses fault earlier. */
    return true;
}

#ifndef K3_VM_H
#define K3_VM_H

#include "isa.h"
#include "memory.h"
#include <signal.h>

#define K3_VM_REGISTER_COUNT K3_ISA_REGISTER_COUNT
/* Bootstrap image/tool buffer size only; never an architectural address limit. */
#define K3_VM_MEMORY_WORDS 6561
#define K3_VM_MEMORY_TRYTES (K3_VM_MEMORY_WORDS * K3_TRYTES_PER_WORD)
#define K3_VM_MAX_ADDRESS K3_ADDRESS_MAX
#define K3_VM_MAX_DEVICES 16

typedef enum k3_vm_status { K3_VM_RUNNING, K3_VM_HALTED, K3_VM_TRAPPED } k3_vm_status;
typedef enum k3_vm_mode { K3_MODE_KERNEL, K3_MODE_USER } k3_vm_mode;
typedef enum k3_trap_reason {
    K3_TRAP_NONE, K3_TRAP_OVERFLOW, K3_TRAP_MEMORY,
    K3_TRAP_ILLEGAL, K3_TRAP_SHIFT, K3_TRAP_EXPLICIT, K3_TRAP_INTERRUPT
} k3_trap_reason;

typedef struct k3_vm k3_vm;
typedef struct k3_vm_callbacks {
    void *user;
    void (*on_step)(void *user, const k3_vm *vm);
    void (*on_stop)(void *user, const k3_vm *vm);
    bool (*on_syscall)(void *user, k3_vm *vm, int32_t code);
    bool (*on_mmio_read)(void *user, k3_vm *vm, k3_addr physical, bt_word *out);
    bool (*on_mmio_write)(void *user, k3_vm *vm, k3_addr physical, const bt_word *value);
} k3_vm_callbacks;

typedef struct k3_device_range {
    k3_addr base, count;
    unsigned flags;
} k3_device_range;

typedef struct k3_control_state {
    bool enabled;
    k3_addr base, va, pa, user_entry, user_stack;
    uint32_t asid;
    unsigned flags;
    size_t limit;
    int status;
    k3_addr kernel_stack;
    bool stack_switch;
} k3_control_state;

/* Deterministic reference clock: counts fetched instruction attempts, not ms. */
typedef struct k3_instruction_timer {
    uint64_t interval, remaining;
    bool enabled;
} k3_instruction_timer;

struct k3_vm {
    bt_word regs[K3_VM_REGISTER_COUNT];
    k3_memory memory;
    k3_control_state control;
    k3_instruction_timer timer;
    k3_addr pc, last_pc, stop_pc;
    uint64_t instruction_count;
    k3_vm_status status;
    k3_trap_reason trap_reason;
    int32_t trap_code;
    k3_page_fault fault;
    uint32_t asid, saved_asid, trap_asid;
    k3_vm_mode mode, saved_mode;
    bool trap_context_valid;
    bool saved_stack_switched;
    bt_word saved_user_stack;
    uint8_t saved_irq_enabled;
    k3_addr saved_pc;
    int64_t trap_vector; /* unsigned logical address in int64_t; -1 disables */
    uint8_t irq_enabled, irq_pending;
    int8_t active_irq;
    k3_addr user_base, user_limit;
    k3_device_range devices[K3_VM_MAX_DEVICES];
    size_t device_count;
    k3_vm_callbacks callbacks;
};

/* init is for a fresh object; destroy before reinitializing. reset preserves mappings/data. */
void k3_vm_init(k3_vm *vm, const k3_vm_callbacks *callbacks);
void k3_vm_destroy(k3_vm *vm);
void k3_vm_reset(k3_vm *vm);
void k3_vm_set_callbacks(k3_vm *vm, const k3_vm_callbacks *callbacks);

/* Supervisor provisioning, atomic contents/mappings on allocation failure. */
bool k3_vm_load(k3_vm *vm, const bt_word *words, size_t count, k3_addr base);
bool k3_vm_get_reg(const k3_vm *vm, uint8_t index, bt_word *out);
bool k3_vm_set_reg(k3_vm *vm, uint8_t index, const bt_word *value);
/* Protected, side-effect-free logical RAM access; device ranges are rejected. */
bool k3_vm_get_mem(const k3_vm *vm, k3_addr address, bt_word *out);
bool k3_vm_set_mem(k3_vm *vm, k3_addr address, const bt_word *value);
/* Execute/data access with device dispatch and detailed fault reporting. */
bool k3_vm_read(k3_vm *vm, k3_addr address, unsigned access, bt_word *out);
bool k3_vm_write(k3_vm *vm, k3_addr address, const bt_word *value);
bool k3_vm_check_user(const k3_vm *vm, k3_addr base, size_t count, unsigned access);
bool k3_vm_check(const k3_vm *vm, k3_addr base, size_t count, unsigned access);
bool k3_vm_dma_read(k3_vm *vm, k3_addr base, bt_word *words, size_t count);
bool k3_vm_dma_write(k3_vm *vm, k3_addr base, const bt_word *words, size_t count);
bool k3_vm_get_tryte(const k3_vm *vm, uint64_t address, tryte_t *out);
bool k3_vm_set_tryte(k3_vm *vm, uint64_t address, tryte_t value);

/* Host-managed MMU controls; all require supervisor mode. Pages are 729 words. */
bool k3_vm_create_space(k3_vm *vm, uint32_t asid);
bool k3_vm_switch_space(k3_vm *vm, uint32_t asid);
bool k3_vm_drop_space(k3_vm *vm, uint32_t asid);
bool k3_vm_map_page(k3_vm *vm, uint32_t asid, k3_addr va, k3_addr pa, unsigned flags);
bool k3_vm_unmap_page(k3_vm *vm, uint32_t asid, k3_addr va);
bool k3_vm_protect_page(k3_vm *vm, uint32_t asid, k3_addr va, unsigned flags);
bool k3_vm_set_memory_limit(k3_vm *vm, size_t bytes);
size_t k3_vm_memory_words(const k3_vm *vm);
bool k3_vm_add_device(k3_vm *vm, k3_addr base, k3_addr count, unsigned flags);

k3_addr k3_vm_pc(const k3_vm *vm);
bool k3_vm_set_pc(k3_vm *vm, k3_addr pc);
k3_vm_status k3_vm_get_status(const k3_vm *vm);
k3_trap_reason k3_vm_trap_reason(const k3_vm *vm);
int32_t k3_vm_trap_code(const k3_vm *vm);
k3_addr k3_vm_stop_pc(const k3_vm *vm);
k3_addr k3_vm_last_pc(const k3_vm *vm);
uint64_t k3_vm_instruction_count(const k3_vm *vm);
k3_vm_status k3_vm_step(k3_vm *vm);
k3_vm_status k3_vm_run(k3_vm *vm, uint64_t max_steps, uint64_t *executed);
/* Terminal sessions count step attempts (including fetch faults). A signal
 * can request a stop at any instruction boundary. The reported count, as
 * for k3_vm_run, is always the number of fetched instructions. */
k3_vm_status k3_vm_run_terminal(k3_vm *vm, uint64_t max_steps, uint64_t *executed,
                                const volatile sig_atomic_t *stop);
void k3_vm_set_trap_vector(k3_vm *vm, int64_t address);
int64_t k3_vm_get_trap_vector(const k3_vm *vm);
void k3_vm_set_mode(k3_vm *vm, k3_vm_mode mode);
k3_vm_mode k3_vm_get_mode(const k3_vm *vm);
k3_addr k3_vm_get_saved_pc(const k3_vm *vm);
void k3_vm_raise_irq(k3_vm *vm, uint8_t line);
void k3_vm_clear_irq(k3_vm *vm, uint8_t line);
void k3_vm_enable_irq(k3_vm *vm, bool enable);
bool k3_vm_irq_enabled(const k3_vm *vm);
uint8_t k3_vm_pending_irqs(const k3_vm *vm);
int8_t k3_vm_active_irq(const k3_vm *vm);
void k3_vm_set_user_bounds(k3_vm *vm, k3_addr base, k3_addr limit);
void k3_vm_get_user_bounds(const k3_vm *vm, k3_addr *base, k3_addr *limit);
#endif

/*
 * arch/k3/kernel/process.c
 *
 * Process management and context switching (switch_to) for K-Three.
 */

#ifdef __K3_NATIVE_T27__
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/ptrace.h>
#include <asm/k3_boot_task.h>
#include <asm/irqflags.h>

/* T27 has no debug registers. The supervisor's per-thread syscall
 * trace bit is the only architecture trace state to disarm on detach.
 * Generic unlink will clear it again under tasklist_lock. */
void ptrace_disable(struct task_struct *child)
{
    clear_tsk_thread_flag(child, TIF_SYSCALL_TRACE);
}

/* Exec discards the old image's saved general registers. The exception
 * frame itself belongs to the current trap. Keep its address and the
 * supervisor continuation intact for the loader and eventual return.
 * A kernel thread executing its first image has no such frame yet. */
void flush_thread(void)
{
    struct pt_regs *regs = current->thread.regs;

    if (regs)
        *regs = (struct pt_regs){ 0 };
}

/* Publish the upstream idle task before Linux first reads current. */
void k3_boot_bind_task(struct task_struct *task, struct thread_info *info)
{
    if (!arch_irqs_disabled() || !task || !info || task_thread_info(task) != info)
        __builtin_trap();
    if (info->task != task || info->cpu || info->preempt_count != INIT_PREEMPT_COUNT)
        __builtin_trap();
    if (task->pid || task->thread.mode != K3_MODE_KERNEL || current)
        __builtin_trap();

    unsigned long base = (unsigned long)info;
    unsigned long top = base + THREAD_SIZE;
    if (top <= base)
        __builtin_trap();
    task->thread.ksp = top;
    k3_preempt_bind(info);
}

#else
#include <stdio.h>
#include <string.h>
#include "vm.h"
#include "arch/k3/include/asm/processor.h"

#define K3_MAX_TASKS 4

struct task_struct {
    int pid;
    char comm[16];
    struct thread_struct thread;
    bt_word regs[K3_VM_REGISTER_COUNT];
    uint64_t pc;
    int state; /* 0 = RUNNING, 1 = SLEEPING, 2 = ZOMBIE */
};

static struct task_struct g_task_table[K3_MAX_TASKS];
static int g_current_pid = 0;

void k3_init_tasks(void)
{
    memset(g_task_table, 0, sizeof(g_task_table));

    /* Task 0: swapper / idle */
    g_task_table[0].pid = 0;
    strncpy(g_task_table[0].comm, "swapper", sizeof(g_task_table[0].comm) - 1);
    g_task_table[0].state = 0;

    /* Task 1: /sbin/init */
    g_task_table[1].pid = 1;
    strncpy(g_task_table[1].comm, "init", sizeof(g_task_table[1].comm) - 1);
    g_task_table[1].state = 0;
}

/*
 * Low-level context switch between two K-Three processes.
 */
void k3_switch_to(k3_vm *vm, int prev_pid, int next_pid)
{
    if (prev_pid < 0 || prev_pid >= K3_MAX_TASKS ||
        next_pid < 0 || next_pid >= K3_MAX_TASKS) {
        return;
    }

    struct task_struct *prev = &g_task_table[prev_pid];
    struct task_struct *next = &g_task_table[next_pid];

    /* 1. Save architecture state of prev task */
    for (int i = 0; i < K3_VM_REGISTER_COUNT; ++i) {
        prev->regs[i] = vm->regs[i];
    }
    prev->pc = vm->pc;

    /* 2. Restore architecture state of next task */
    for (int i = 0; i < K3_VM_REGISTER_COUNT; ++i) {
        vm->regs[i] = next->regs[i];
    }
    vm->pc = next->pc;

    g_current_pid = next_pid;
}
#endif /* __K3_NATIVE_T27__ */

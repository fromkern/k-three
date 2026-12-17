/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/irqflags.h>
#include <asm/barrier.h>
#include <k3/atomic.h>
void arch_local_irq_enable(void){barrier();if(k3t_write(17,1)!=0)__builtin_trap();barrier();}
void arch_local_irq_disable(void){barrier();if(k3t_write(17,0)!=0)__builtin_trap();barrier();}
unsigned long arch_local_irq_save(void){barrier();int state=k3t_local_irq_save();if(state<0)__builtin_trap();barrier();return state;}
void arch_local_irq_restore(unsigned long state){barrier();if(state>1UL || !k3t_local_irq_restore(state))__builtin_trap();barrier();}
_Bool arch_irqs_disabled_flags(unsigned long state){if(state>1UL)__builtin_trap();return state==0UL;}
unsigned long arch_local_save_flags(void)
{
    barrier();
    int state = k3t_read(17);
    barrier();
    if (state != 0 && state != 1)
        __builtin_trap();
    return state;
}
_Bool arch_irqs_disabled(void){return arch_irqs_disabled_flags(arch_local_save_flags());}

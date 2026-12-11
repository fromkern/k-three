/* SPDX-License-Identifier: GPL-2.0-only */
/* Local interrupt-serialized word operations for the reference single core. */
#include <k3/atomic.h>
k3_word k3t_local_irq_save(void) {
    k3_word saved=k3t_read(17);
    if ((saved!=0 && saved!=1) || k3t_write(17,0)!=0) return -1;
    return saved;
}
k3_word k3t_local_irq_restore(k3_word saved) {
    if (saved!=0 && saved!=1) return 0;
    return k3t_write(17,saved)==0;
}
k3_word k3t_atomic_word(k3_word operation,k3_word *target,k3_word first,k3_word second,k3_word *out) {
    if (target==0 || out==0 || operation<0 || operation>2) return 0;
    k3_word saved=k3t_local_irq_save();
    if (saved<0) return 0;
    k3_word asid=k3t_read(21);
    k3_addr physical_target=0; k3_addr physical_out=0;
    if (k3t_translate(asid,target,3,&physical_target)==0 ||
        k3t_translate(asid,out,2,&physical_out)==0 || physical_target==physical_out) {
        k3t_local_irq_restore(saved);
        return 0;
    }
    k3_word old=*target; k3_word value=old;
    if (operation==0) value=first;
    else if (operation==1) {
        if (old==first) value=second;
    } else {
        if (first>=0 && old>K3_NATIVE_WORD_MAX-first)
            value=(old-K3_NATIVE_WORD_MAX)+(first-K3_NATIVE_WORD_MAX)-1;
        else if (first<0 && old<K3_NATIVE_WORD_MIN-first)
            value=(old+K3_NATIVE_WORD_MAX)+(first+K3_NATIVE_WORD_MAX)+1;
        else value=old+first;
    }
    if (operation!=1 || old==first) *target=value;
    if (operation==2) *out=value;
    else *out=old;
    return k3t_local_irq_restore(saved);
}
k3_word k3t_atomic_exchange(k3_word *target,k3_word value,k3_word *old) {
    return k3t_atomic_word(0,target,value,0,old);
}
k3_word k3t_atomic_cmpxchg(k3_word *target,k3_word expected,k3_word desired,k3_word *old) {
    return k3t_atomic_word(1,target,expected,desired,old);
}
k3_word k3t_atomic_add(k3_word delta,k3_word *target,k3_word *result) {
    return k3t_atomic_word(2,target,delta,0,result);
}

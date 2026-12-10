/* SPDX-License-Identifier: GPL-2.0-only */
#include <k3/control.h>
k3_word k3t_read(k3_word index) {
    if (index<0 || index>=32) return -1;
    k3_word *p=K3_NATIVE_CONTROL_BASE+index;
    return *p;
}
k3_word k3t_write(k3_word index, k3_word value) {
    if (index<0 || index>=32) return -1;
    k3_word *p=K3_NATIVE_CONTROL_BASE+index;
    *p=value;
    k3_word *status=K3_NATIVE_CONTROL_BASE+5;
    return *status;
}
k3_word k3t_command(k3_word command) {
    return k3t_write(0,command)==0;
}
k3_word k3t_map(k3_word asid, k3_addr va, k3_addr pa, k3_word flags) {
    if (k3t_write(1,asid)!=0 || k3t_write(2,va)!=0 ||
        k3t_write(3,pa)!=0 || k3t_write(4,flags)!=0) return 0;
    return k3t_command(1);
}
k3_word k3t_unmap(k3_word asid, k3_addr va) {
    if (k3t_write(1,asid)!=0 || k3t_write(2,va)!=0) return 0;
    return k3t_command(2);
}
k3_word k3t_translate(k3_word asid, k3_addr va, k3_word access, k3_addr *out) {
    if (out==0 || k3t_write(1,asid)!=0 || k3t_write(2,va)!=0 || k3t_write(4,access)!=0) return 0;
    if (k3t_command(9)==0) return 0;
    *out=k3t_read(3);
    return 1;
}

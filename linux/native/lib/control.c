/* SPDX-License-Identifier: GPL-2.0-only */
#include <k3/control.h>
k3_word k3t_read(k3_word index) {
    k3_word *p=K3_NATIVE_CONTROL_BASE+index;
    return *p;
}
k3_word k3t_write(k3_word index, k3_word value) {
    k3_word *p=K3_NATIVE_CONTROL_BASE+index;
    *p=value;
    return 0;
}
k3_word k3t_command(k3_word command) {
    k3t_write(0,command);
    return k3t_read(5)==0;
}
k3_word k3t_map(k3_word asid, k3_addr va, k3_addr pa, k3_word flags) {
    k3t_write(1,asid); k3t_write(2,va);
    k3t_write(3,pa); k3t_write(4,flags);
    return k3t_command(1);
}
k3_word k3t_unmap(k3_word asid, k3_addr va) {
    k3t_write(1,asid); k3t_write(2,va);
    return k3t_command(2);
}

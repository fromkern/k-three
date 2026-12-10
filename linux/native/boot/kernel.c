/* SPDX-License-Identifier: GPL-2.0-only */
/* Native C prerequisite integration; this is not upstream Linux. */
#include "common.h"

int k3t_code_pfn=0;
int k3t_stack_pfn=0;
int k3t_data_pfn=0;
int k3t_fault_count=0;
int k3t_fault_saved_pc=0;
int k3t_baseline_frames=0;

int k3t_kernel_boot(int *blob, int words, int image_start, int image_end) {
    if (sizeof(int)!=1 || words<=0 || words>729) return -10;
    if (k3t_buddy_init(RAM_PFN,5)==0 || k3t_buddy_validate()==0) return -11;
    k3t_baseline_frames=k3t_read(24);
    if (k3t_buddy_alloc(0,&k3t_code_pfn)==0 || k3t_buddy_alloc(0,&k3t_stack_pfn)==0) return -12;
    int code_pa=0; int stack_pa=0;
    if (k3t_pfn_to_addr(k3t_code_pfn,&code_pa)==0 || k3t_pfn_to_addr(k3t_stack_pfn,&stack_pa)==0) return -13;
    k3t_write(1,1);
    if (k3t_command(4)==0) return -14;
    if (k3t_map(0,USER_CODE,code_pa,3)==0 || k3t_map(1,USER_CODE,code_pa,13)==0) return -15;
    int i;
    if (k3t_memmove(USER_CODE,blob,words)==0) return -16;
    if (k3t_unmap(0,USER_CODE)==0 || k3t_map(1,USER_STACK_PAGE,stack_pa,11)==0) return -16;
    k3t_write(1,0); k3t_write(2,KERNEL_STACK_PAGE); k3t_write(4,3);
    if (k3t_command(3)==0) return -17;
    k3t_write(26,KERNEL_STACK);
    if (k3t_read(5)!=0) return -18;
    int first=k3t_addr_to_pfn(image_start);
    int last=k3t_addr_to_pfn(image_end-1);
    for (i=first;i<=last;i++) {
        int address=0;
        if (k3t_pfn_to_addr(i,&address)==0 || k3t_map(1,address,address,7)==0) return -19;
    }
    if (k3t_map(1,KERNEL_STACK_PAGE,KERNEL_STACK_PAGE,3)==0 || k3t_map(1,CTL,CTL,3)==0) return -20;
    k3t_write(18,USER_CODE); k3t_write(19,USER_STACK);
    k3t_write(1,1);
    if (k3t_command(5)==0) return -21;
    k3t_command(7);
    return -22;
}

/* Saved frame words: r6, r5, r4, r3, r2, r1, r0. */
int k3t_dispatch(int *frame) {
    if (k3t_read(13)!=1 || k3t_read(12)!=1) return -30;
    int reason=k3t_read(10);
    if (reason==2) {
        if (k3t_fault_count!=0 || k3t_read(8)!=2 || k3t_read(7)!=1 || k3t_read(16)!=1 || k3t_read(6)!=USER_DATA) return -31;
        k3t_fault_saved_pc=k3t_read(11);
        if (k3t_buddy_alloc(0,&k3t_data_pfn)==0) return -32;
        int physical=0;
        if (k3t_pfn_to_addr(k3t_data_pfn,&physical)==0) return -33;
        int frames=k3t_read(24);
        if (k3t_map(1,USER_DATA,physical,11)==0 || k3t_read(24)!=frames) return -34;
        k3t_fault_count=1;
        return 0;
    }
    if (reason!=5) return -35;
    int code=k3t_read(9);
    if (code==2) {
        int received=0;
        if (frame[6]!=456 || k3t_copy_from_user(&received,1,USER_DATA,1)!=0 || received!=123) return -43;
        if (k3t_copy_to_user(1,USER_DATA,&frame[6],1)!=0) return -44;
        frame[6]=17;
        return 0;
    }
    if (code==1) {
        int *uart=6000;
        *uart=frame[6];
        frame[6]=0;
        return 0;
    }
    if (code!=0 || frame[6]!=42 || k3t_fault_count!=1) return -36;
    if (k3t_buddy_free_pages()!=240 || k3t_buddy_validate()==0) return -37;
    if (k3t_code_pfn!=RAM_PFN || k3t_stack_pfn!=RAM_PFN+1 || k3t_data_pfn!=RAM_PFN+2) return -38;
    if (k3t_unmap(1,USER_CODE)==0 || k3t_unmap(1,USER_STACK_PAGE)==0 || k3t_unmap(1,USER_DATA)==0) return -39;
    if (k3t_buddy_free(k3t_code_pfn,0)==0 || k3t_buddy_free(k3t_stack_pfn,0)==0 || k3t_buddy_free(k3t_data_pfn,0)==0) return -40;
    if (k3t_buddy_free_pages()!=243 || k3t_buddy_largest_order()!=5 || k3t_buddy_validate()==0) return -41;
    if (k3t_read(24)!=k3t_baseline_frames) return -42;
    return 1;
}

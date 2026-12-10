/* SPDX-License-Identifier: GPL-2.0-only */
/* Native C timer-driven round robin prerequisite. Not Linux sched/core.c. */
#include "common.h"
int k3t_code_pfn=0;
int k3t_stack_pfns[2];
int k3t_data_pfns[2];
int k3t_faults[2];
int k3t_exits[2];
/* r6..r0, PC, SP, ASID, runnable, timer preemptions */
int k3t_contexts[24];
int k3t_current=1;
int k3t_timer_switches=0;
int k3t_fault_saved_pc=0;
int k3t_baseline_frames=0;
int k3t_image_first=0;
int k3t_image_last=0;

int k3t_timer(int enabled) {
    int *control=6007;
    if (enabled!=0) *control=1;
    else *control=2;
    return 0;
}

int k3t_setup_task(int asid, int code_pa) {
    int stack_pa=0;
    if (k3t_pfn_to_addr(k3t_stack_pfns[asid-1],&stack_pa)==0) return 0;
    k3t_write(1,asid);
    if (k3t_command(4)==0) return 0;
    if (k3t_map(asid,USER_CODE,code_pa,13)==0 || k3t_map(asid,USER_STACK_PAGE,stack_pa,11)==0) return 0;
    int i;
    for (i=k3t_image_first;i<=k3t_image_last;i++) {
        int address=0;
        if (k3t_pfn_to_addr(i,&address)==0 || k3t_map(asid,address,address,7)==0) return 0;
    }
    if (k3t_map(asid,KERNEL_STACK_PAGE,KERNEL_STACK_PAGE,3)==0 || k3t_map(asid,CTL,CTL,3)==0 || k3t_map(asid,5832,5832,3)==0) return 0;
    int offset=(asid-1)*12;
    k3t_contexts[offset+7]=USER_CODE;
    k3t_contexts[offset+8]=USER_STACK;
    k3t_contexts[offset+9]=asid;
    k3t_contexts[offset+10]=1;
    return 1;
}

int k3t_kernel_boot(int *blob, int words, int image_start, int image_end) {
    if (sizeof(int)!=1 || words<=0 || words>729) return -10;
    if (k3t_buddy_init(RAM_PFN,5)==0 || k3t_buddy_validate()==0) return -11;
    k3t_baseline_frames=k3t_read(24);
    if (k3t_buddy_alloc(0,&k3t_code_pfn)==0 || k3t_buddy_alloc(0,&k3t_stack_pfns[0])==0 || k3t_buddy_alloc(0,&k3t_stack_pfns[1])==0) return -12;
    int code_pa=0;
    if (k3t_pfn_to_addr(k3t_code_pfn,&code_pa)==0 || k3t_map(0,USER_CODE,code_pa,3)==0) return -13;
    if (k3t_memmove(USER_CODE,blob,words)==0) return -14;
    k3t_image_first=k3t_addr_to_pfn(image_start);
    k3t_image_last=k3t_addr_to_pfn(image_end-1);
    if (k3t_setup_task(1,code_pa)==0 || k3t_setup_task(2,code_pa)==0 || k3t_unmap(0,USER_CODE)==0) return -15;
    k3t_write(1,0); k3t_write(2,KERNEL_STACK_PAGE); k3t_write(4,3);
    if (k3t_command(3)==0) return -16;
    k3t_write(26,KERNEL_STACK);
    if (k3t_read(5)!=0) return -17;
    k3t_write(18,USER_CODE); k3t_write(19,USER_STACK);
    k3t_write(1,1);
    if (k3t_command(5)==0) return -18;
    k3t_write(17,1);
    int *interval=6006; *interval=20000;
    k3t_timer(1);
    k3t_command(7);
    return -19;
}

int k3t_save_context(int *frame, int offset) {
    int i;
    for (i=0;i<7;i++) k3t_contexts[offset+i]=frame[i];
    k3t_contexts[offset+7]=k3t_read(11);
    k3t_contexts[offset+8]=k3t_read(27);
    k3t_contexts[offset+9]=k3t_read(12);
    return 0;
}

int k3t_select_context(int *frame) {
    int selected=3-k3t_current;
    int offset=(selected-1)*12;
    if (k3t_contexts[offset+10]==0) {
        selected=k3t_current; offset=(selected-1)*12;
        if (k3t_contexts[offset+10]==0) return 0;
    }
    int i;
    for (i=0;i<7;i++) frame[i]=k3t_contexts[offset+i];
    k3t_write(11,k3t_contexts[offset+7]);
    k3t_write(27,k3t_contexts[offset+8]);
    k3t_write(12,k3t_contexts[offset+9]);
    k3t_write(13,1);
    k3t_current=selected;
    k3t_timer(1);
    return 1;
}

int k3t_dispatch(int *frame) {
    k3t_timer(0);
    int asid=k3t_read(12);
    if (k3t_read(13)!=1) return -300;
    if (asid!=k3t_current) return -3000-asid*10-k3t_current;
    if (asid<1 || asid>2) return -30000-asid;
    int task=asid-1;
    int offset=task*12;
    int reason=k3t_read(10);
    if (reason==2) {
        if (k3t_faults[task]!=0 || k3t_read(8)!=2 || k3t_read(7)!=1 || k3t_read(16)!=asid || k3t_read(6)!=USER_DATA) return -31;
        k3t_fault_saved_pc=k3t_read(11);
        if (k3t_buddy_alloc(0,&k3t_data_pfns[task])==0) return -32;
        int physical=0;
        if (k3t_pfn_to_addr(k3t_data_pfns[task],&physical)==0 || k3t_map(0,USER_DATA,physical,3)==0 || k3t_map(asid,USER_DATA,physical,11)==0) return -33;
        int *data=USER_DATA;
        data[0]=asid; data[1]=0;
        if (k3t_unmap(0,USER_DATA)==0) return -34;
        k3t_faults[task]=1;
        k3t_timer(1);
        return 0;
    }
    if (reason==6) {
        if (k3t_read(29)!=0) return -35;
        k3t_save_context(frame,offset);
        k3t_contexts[offset+11]+=1;
        k3t_timer_switches+=1;
        if (k3t_select_context(frame)==0) return -36;
        return 0;
    }
    if (reason!=5 || k3t_read(9)!=0 || frame[6]!=40+asid || k3t_faults[task]!=1 || k3t_exits[task]!=0) return -37;
    k3t_exits[task]=frame[6];
    k3t_contexts[offset+10]=0;
    if (k3t_unmap(asid,USER_CODE)==0 || k3t_unmap(asid,USER_STACK_PAGE)==0 || k3t_unmap(asid,USER_DATA)==0) return -38;
    if (k3t_buddy_free(k3t_stack_pfns[task],0)==0 || k3t_buddy_free(k3t_data_pfns[task],0)==0 || k3t_buddy_validate()==0) return -39;
    if (k3t_exits[0]!=0 && k3t_exits[1]!=0) {
        if (k3t_exits[0]!=41 || k3t_exits[1]!=42 || k3t_contexts[11]<2 || k3t_contexts[23]<2 || k3t_timer_switches<4) return -40;
        if (k3t_buddy_free(k3t_code_pfn,0)==0 || k3t_buddy_free_pages()!=243 || k3t_buddy_largest_order()!=5 || k3t_buddy_validate()==0) return -41;
        if (k3t_read(24)!=k3t_baseline_frames) return -42;
        int *uart=6000; *uart=84; *uart=50; *uart=55; *uart=83; *uart=10;
        return 1;
    }
    if (k3t_select_context(frame)==0) return -43;
    return 0;
}

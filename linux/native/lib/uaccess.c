/* SPDX-License-Identifier: GPL-2.0-only */
/* Reference word-native user copy with permission preflight and temporary
 * supervisor aliases. Not Linux exception-table fault recovery or SMP uaccess.
 */
#include <k3/uaccess.h>

k3_word k3t_uaccess_before(k3_addr a, k3_addr b) {
    if (a>=0 && b<0) return 1;
    if (a<0 && b>=0) return 0;
    return a<b;
}

k3_word k3t_uaccess_check(k3_word asid, k3_addr address, k3_word count, k3_word access) {
    k3_word i;
    for (i=0;i<count;i++) {
        k3_addr physical=0;
        /* Query each word: device ranges and legacy user bounds can occupy
         * only part of a page. Page-endpoint checks alone are insufficient. */
        if (k3t_translate(asid,address,access,&physical)==0) return 0;
        if (i<count-1 && k3t_addr_add(address,1,&address)==0) return 0;
    }
    return 1;
}

/* Operation 0 reads user data, 1 writes from supervisor memory and
 * 2 clears the user mapping without a source buffer. */
k3_word k3t_uaccess_move(k3_addr kernel, k3_word asid, k3_addr user, k3_word count, k3_word operation) {
    if (count<0) return -1;
    if (count==0) return 0;
    if (asid<=0 || asid>=4294967295 || k3t_read(21)!=0) return count;
    k3_addr last=0;
    if (operation!=2) {
        if (k3t_addr_add(kernel,count-1,&last)==0) return count;
        if (k3t_uaccess_before(kernel,K3_NATIVE_UACCESS_WINDOW+729)!=0 && k3t_uaccess_before(last,K3_NATIVE_UACCESS_WINDOW)==0) return count;
    }
    if (k3t_addr_add(user,count-1,&last)==0) return count;
    k3_word user_access=9; k3_word kernel_access=2;
    if (operation!=0) { user_access=10; kernel_access=1; }
    if ((operation!=2 && k3t_uaccess_check(0,kernel,count,kernel_access)==0) || k3t_uaccess_check(asid,user,count,user_access)==0) return count;
    k3_word left=count;
    while (left>0) {
        k3_addr physical=0; k3_addr page=0;
        if (k3t_translate(asid,user,user_access,&physical)==0) return left;
        k3_word offset=k3t_page_offset(physical);
        k3_word chunk=729-offset;
        if (chunk>left) chunk=left;
        if (k3t_pfn_to_addr(k3t_addr_to_pfn(physical),&page)==0 || k3t_map(0,K3_NATIVE_UACCESS_WINDOW,page,3)==0) return left;
        k3_addr window=K3_NATIVE_UACCESS_WINDOW+offset;
        k3_word copied=0;
        if (operation==2) copied=k3t_memset(window,0,chunk);
        else if (operation!=0) copied=k3t_memmove(window,kernel,chunk);
        else copied=k3t_memmove(kernel,window,chunk);
        if (k3t_unmap(0,K3_NATIVE_UACCESS_WINDOW)==0) return -1;
        if (copied==0) return left;
        left-=chunk;
        if (left>0 && ((operation!=2 && k3t_addr_add(kernel,chunk,&kernel)==0) || k3t_addr_add(user,chunk,&user)==0)) return left;
    }
    return 0;
}

k3_word k3t_copy_from_user(k3_addr destination, k3_word asid, k3_addr source, k3_word count) {
    return k3t_uaccess_move(destination,asid,source,count,0);
}
k3_word k3t_copy_to_user(k3_word asid, k3_addr destination, k3_addr source, k3_word count) {
    return k3t_uaccess_move(source,asid,destination,count,1);
}
k3_word k3t_clear_user(k3_word asid, k3_addr destination, k3_word count) {
    return k3t_uaccess_move(0,asid,destination,count,2);
}

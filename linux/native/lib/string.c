/* SPDX-License-Identifier: GPL-2.0-only */
/* Native counterparts of generic lib/string.c loop purposes, Linux 6.18.67.
 * Explicit word units and checked address traversal replace binary byte and
 * signed pointer-order assumptions. No upstream export or GNU C ABI claimed.
 */
#include <k3/string.h>

k3_word k3t_span_end(k3_addr start, k3_word count, k3_addr *last) {
    if (count < 0 || last == 0) return 0;
    if (count == 0) { *last=start; return 1; }
    return k3t_addr_add(start,count-1,last);
}

k3_word k3t_memset(k3_addr destination, k3_word value, k3_word count) {
    k3_addr end=0;
    if (k3t_span_end(destination,count,&end)==0) return 0;
    k3_word i;
    for (i=0;i<count;i++) {
        k3_word *cell=destination;
        *cell=value;
        if (i<count-1) k3t_addr_add(destination,1,&destination);
    }
    return 1;
}

k3_word k3t_memmove(k3_addr destination, k3_addr source, k3_word count) {
    k3_addr destination_end=0; k3_addr source_end=0;
    if (k3t_span_end(destination,count,&destination_end)==0 || k3t_span_end(source,count,&source_end)==0) return 0;
    if (count==0 || destination==source) return 1;
    k3_word backwards=0;
    if (destination<0 && source>=0) backwards=1;
    else if ((destination<0)==(source<0) && destination>source) backwards=1;
    k3_word direction=1;
    if (backwards!=0) {
        destination=destination_end; source=source_end; direction=-1;
    }
    k3_word i;
    for (i=0;i<count;i++) {
        k3_word *from=source; k3_word *to=destination;
        *to=*from;
        if (i<count-1) {
            k3t_addr_add(source,direction,&source);
            k3t_addr_add(destination,direction,&destination);
        }
    }
    return 1;
}

k3_word k3t_memcmp(k3_addr first, k3_addr second, k3_word count, k3_word *out) {
    k3_addr end=0;
    if (out==0 || k3t_span_end(first,count,&end)==0 || k3t_span_end(second,count,&end)==0) return 0;
    k3_word i;
    for (i=0;i<count;i++) {
        k3_word *a=first; k3_word *b=second;
        if (*a<*b) { *out=-1; return 1; }
        if (*a>*b) { *out=1; return 1; }
        if (i<count-1) {
            k3t_addr_add(first,1,&first); k3t_addr_add(second,1,&second);
        }
    }
    *out=0;
    return 1;
}

k3_word k3t_strnlen(k3_addr source, k3_word limit, k3_word *out) {
    k3_addr end=0;
    if (out==0 || k3t_span_end(source,limit,&end)==0) return 0;
    k3_word i;
    for (i=0;i<limit;i++) {
        k3_word *cell=source;
        if (*cell==0) { *out=i; return 1; }
        if (i<limit-1) k3t_addr_add(source,1,&source);
    }
    *out=limit;
    return 1;
}

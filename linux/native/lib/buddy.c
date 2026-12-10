/* SPDX-License-Identifier: GPL-2.0-only */
/* Three-way buddy reference component. A block at order n has 3^n pages.
 * The packed ternary tree uses 0=free, +1=split, -1=allocated. Callers serialize
 * mutations and supply a RAM-only region; no MMU map/unmap or zeroing occurs.
 */
#include <k3/buddy.h>
k3_word k3t_buddy_map[14];
k3_word k3t_buddy_bins[6];
k3_word k3t_buddy_active=0;
k3_word k3t_buddy_base=0;
k3_word k3t_buddy_order=0;
k3_word k3t_buddy_pages=0;
k3_word k3t_buddy_available=0;
k3_word k3t_buddy_audit_bins[6];
k3_word k3t_buddy_audit_free=0;
k3_word k3t_buddy_audit_used=0;
/* With no intervening free, the next lowest eligible block cannot precede
 * the last allocation at that order. Free invalidates all six lower bounds. */
k3_word k3t_buddy_hints[6];

k3_word k3t_buddy_span(k3_word order) {
    if (order < 0 || order > 5) return 0;
    return 1 << order;
}

k3_word k3t_buddy_node(k3_word node) {
    k3_word state=2;
    k3t_map_get(k3t_buddy_map,364,node,&state);
    return state;
}

k3_word k3t_buddy_mark(k3_word node, k3_word state) {
    return k3t_map_set(k3t_buddy_map,364,node,state);
}

k3_word k3t_buddy_init(k3_word base_pfn, k3_word order) {
    k3_word pages=k3t_buddy_span(order);
    if (pages == 0 || base_pfn < 0 || base_pfn > K3_NATIVE_PAGE_COUNT-pages || base_pfn-(base_pfn >> order)*pages != 0) return 0;
    if (k3t_buddy_active != 0 && k3t_buddy_node(0) != 0) return 0;
    k3_word i;
    for (i=0; i<14; i++) k3t_buddy_map[i]=0;
    for (i=0; i<6; i++) { k3t_buddy_bins[i]=0; k3t_buddy_hints[i]=0; }
    k3t_buddy_base=base_pfn;
    k3t_buddy_order=order;
    k3t_buddy_pages=pages;
    k3t_buddy_available=pages;
    k3t_buddy_bins[order]=1;
    k3t_buddy_active=1;
    return 1;
}

k3_word k3t_buddy_take(k3_word node, k3_word level, k3_word offset, k3_word wanted) {
    if (offset < k3t_buddy_hints[wanted] && offset+k3t_buddy_span(level) <= k3t_buddy_hints[wanted]) return -1;
    k3_word state=k3t_buddy_node(node);
    if (state == -1 || level < wanted) return -1;
    if (level == wanted) {
        if (state != 0) return -1;
        k3t_buddy_mark(node,-1);
        k3t_buddy_bins[level]-=1;
        return offset;
    }
    if (state == 0) {
        k3t_buddy_mark(node,1);
        k3t_buddy_bins[level]-=1;
        k3t_buddy_bins[level-1]+=3;
        k3t_buddy_mark(node*3+1,0);
        k3t_buddy_mark(node*3+2,0);
        k3t_buddy_mark(node*3+3,0);
    } else if (state != 1) return -1;
    k3_word span=k3t_buddy_span(level-1);
    k3_word child;
    for (child=0; child<3; child++) {
        k3_word found=k3t_buddy_take(node*3+1+child,level-1,offset+child*span,wanted);
        if (found >= 0) return found;
    }
    return -1;
}

k3_word k3t_buddy_alloc(k3_word order, k3_word *out_pfn) {
    if (k3t_buddy_active == 0 || out_pfn == 0 || order < 0 || order > k3t_buddy_order) return 0;
    k3_word available=0;
    k3_word i;
    for (i=order; i<=k3t_buddy_order; i++) {
        if (k3t_buddy_bins[i] > 0) { available=1; break; }
    }
    if (available == 0) return 0;
    k3_word offset=k3t_buddy_take(0,k3t_buddy_order,0,order);
    if (offset < 0) return 0;
    k3t_buddy_available-=k3t_buddy_span(order);
    k3t_buddy_hints[order]=offset+k3t_buddy_span(order);
    *out_pfn=k3t_buddy_base+offset;
    return 1;
}

k3_word k3t_buddy_free(k3_word pfn, k3_word order) {
    if (k3t_buddy_active == 0 || order < 0 || order > k3t_buddy_order) return 0;
    if (pfn < k3t_buddy_base || pfn >= k3t_buddy_base+k3t_buddy_pages) return 0;
    k3_word offset=pfn-k3t_buddy_base;
    k3_word span=k3t_buddy_span(order);
    if (offset-(offset >> order)*span != 0) return 0;
    k3_word node=0;
    k3_word level=k3t_buddy_order;
    k3_word beginning=0;
    while (level > order) {
        if (k3t_buddy_node(node) != 1) return 0;
        k3_word child_span=k3t_buddy_span(level-1);
        k3_word child=0;
        k3_word relative=offset-beginning;
        if (relative >= child_span*2) child=2;
        else if (relative >= child_span) child=1;
        node=node*3+1+child;
        beginning+=child*child_span;
        level--;
    }
    if (beginning != offset || k3t_buddy_node(node) != -1) return 0;
    k3_word i;
    for (i=0; i<6; i++) k3t_buddy_hints[i]=0;
    k3t_buddy_mark(node,0);
    k3t_buddy_bins[level]+=1;
    k3t_buddy_available+=span;
    while (node > 0) {
        k3_word parent=(node-1) >> 1;
        if ((node-1)-parent*3 < 0) parent--;
        k3_word first=parent*3+1;
        if (k3t_buddy_node(first) != 0 || k3t_buddy_node(first+1) != 0 || k3t_buddy_node(first+2) != 0) break;
        k3t_buddy_mark(parent,0);
        k3t_buddy_bins[level]-=3;
        k3t_buddy_bins[level+1]+=1;
        node=parent;
        level++;
    }
    return 1;
}

k3_word k3t_buddy_free_pages() {
    if (k3t_buddy_active == 0) return -1;
    return k3t_buddy_available;
}

k3_word k3t_buddy_largest_order() {
    if (k3t_buddy_active == 0) return -1;
    k3_word i;
    for (i=k3t_buddy_order; i>=0; i--) {
        if (k3t_buddy_bins[i] > 0) return i;
    }
    return -1;
}

k3_word k3t_buddy_audit(k3_word node, k3_word level) {
    k3_word state=k3t_buddy_node(node);
    if (state == 0) {
        k3t_buddy_audit_free+=k3t_buddy_span(level);
        k3t_buddy_audit_bins[level]+=1;
        return 1;
    }
    if (state == -1) {
        k3t_buddy_audit_used+=k3t_buddy_span(level);
        return 1;
    }
    if (state != 1 || level <= 0) return 0;
    if (k3t_buddy_audit(node*3+1,level-1) == 0) return 0;
    if (k3t_buddy_audit(node*3+2,level-1) == 0) return 0;
    return k3t_buddy_audit(node*3+3,level-1);
}

k3_word k3t_buddy_validate() {
    if (k3t_buddy_active == 0) return 0;
    k3t_buddy_audit_free=0; k3t_buddy_audit_used=0;
    k3_word i;
    for (i=0; i<6; i++) k3t_buddy_audit_bins[i]=0;
    if (k3t_buddy_audit(0,k3t_buddy_order) == 0) return 0;
    if (k3t_buddy_audit_free != k3t_buddy_available || k3t_buddy_audit_free+k3t_buddy_audit_used != k3t_buddy_pages) return 0;
    for (i=0; i<6; i++) {
        if (k3t_buddy_bins[i] != k3t_buddy_audit_bins[i]) return 0;
    }
    return 1;
}

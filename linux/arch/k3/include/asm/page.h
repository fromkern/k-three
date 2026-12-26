/* Native page geometry; the historical host reference is separate. */
#ifndef _ASM_K3_PAGE_H
#define _ASM_K3_PAGE_H
#ifndef __K3_NATIVE_T27__
#include "host/page.h"
#else
#define K3_PAGE_TRITS 6
/* FLATMEM indexes from the first registered RAM page. The reference
 * VM keeps low devices, the control bank and the image gap outside it. */
extern unsigned long min_low_pfn;
#define ARCH_PFN_OFFSET min_low_pfn
#define K3_PAGE_SIZE 729UL
#define PAGE_SIZE K3_PAGE_SIZE

/* The reference CPU has no virtually indexed cache. kmap_local_page()
 * supplies the supervisor alias, so user and kernel pages use the same
 * full-cell operations. Check spans before writing even the first word.
 */
static inline void clear_page(void *address)
{
    unsigned long *cells = address;
    if ((unsigned long)address > 7625597484986UL - (PAGE_SIZE - 1))
        __builtin_trap();
    for (unsigned long i = 0; i < PAGE_SIZE; ++i)
        cells[i] = 0;
}

static inline void copy_page(void *target, const void *source)
{
    unsigned long *dst = target;
    const unsigned long *src = source;
    if ((unsigned long)target > 7625597484986UL - (PAGE_SIZE - 1) ||
        (unsigned long)source > 7625597484986UL - (PAGE_SIZE - 1))
        __builtin_trap();
    for (unsigned long i = 0; i < PAGE_SIZE; ++i)
        dst[i] = src[i];
}

struct page;
static inline void clear_user_page(void *address, unsigned long vaddr, struct page *page)
{
    clear_page(address);
}

static inline void copy_user_page(void *target, const void *source,
                                  unsigned long vaddr, struct page *page)
{
    copy_page(target, source);
}
#define K3_EXT_TOTAL_PAGES 10460353203UL
#define K3_TOTAL_PAGES K3_EXT_TOTAL_PAGES
#define K3_PAGE_DOWN(address) (((unsigned long)(address)/729UL)*729UL)
unsigned long k3_page_align(unsigned long address);
int k3_get_order(unsigned long words);
unsigned long k3_pfn_up(unsigned long address);
unsigned long k3_pfn_phys(unsigned long pfn);
#define PAGE_ALIGN(address) k3_page_align((unsigned long)(address))
/* No binary PAGE_MASK or PAGE_SHIFT describes 729 native words. */
#define K3_CONST_PAGE_ORDER(n) ((unsigned long)(n)<=729UL ? 0 : (unsigned long)(n)<=2187UL ? 1 : (unsigned long)(n)<=6561UL ? 2 : (unsigned long)(n)<=19683UL ? 3 : (unsigned long)(n)<=59049UL ? 4 : (unsigned long)(n)<=177147UL ? 5 : (unsigned long)(n)<=531441UL ? 6 : (unsigned long)(n)<=1594323UL ? 7 : (unsigned long)(n)<=4782969UL ? 8 : (unsigned long)(n)<=14348907UL ? 9 : (unsigned long)(n)<=43046721UL ? 10 : (unsigned long)(n)<=129140163UL ? 11 : (unsigned long)(n)<=387420489UL ? 12 : (unsigned long)(n)<=1162261467UL ? 13 : (unsigned long)(n)<=3486784401UL ? 14 : (unsigned long)(n)<=10460353203UL ? 15 : (unsigned long)(n)<=31381059609UL ? 16 : (unsigned long)(n)<=94143178827UL ? 17 : (unsigned long)(n)<=282429536481UL ? 18 : (unsigned long)(n)<=847288609443UL ? 19 : (unsigned long)(n)<=2541865828329UL ? 20 : 21)
#define get_order(n) (__builtin_constant_p(n) && (unsigned long)(n)!=0 ? K3_CONST_PAGE_ORDER(n) : k3_get_order(n))
#endif
#endif

/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/sock.h>
#include <asm/k3_socket_flags.h>

static struct page pages[5];
static struct net_iov iov;
/* The standalone VM image owns this five-page descriptor map. */
struct page *mem_map = pages;
unsigned long max_mapnr = ARRAY_SIZE(pages);

int k3_net_datagram(void);
int k3_net_datagram(void)
{
    skb_frag_t frag = { 0 };
    struct page *p;
    unsigned int off, len, copied, visits = 0;
    unsigned int start = PAGE_SIZE * 2 + PAGE_SIZE - 1;
    unsigned int count = PAGE_SIZE + 2;

    frag.netmem = net_iov_to_netmem(&iov);
    if (!skb_frag_is_net_iov(&frag) || skb_frag_page(&frag))
        return 7;
    frag.netmem = page_to_netmem(pages);
    if (skb_frag_is_net_iov(&frag) || skb_frag_page(&frag) != pages)
        return 6;
    skb_frag_off_set(&frag, start);
    skb_frag_size_set(&frag, count);
    skb_frag_foreach_page(&frag, skb_frag_off(&frag), skb_frag_size(&frag),
                          p, off, len, copied) {
        if (p != pages + 2 || off != PAGE_SIZE - 1 || len != count || copied)
            return 1;
        visits++;
    }
    if (visits != 1 || copied != count)
        return 2;
    skb_frag_off_add(&frag, 1);
    skb_frag_foreach_page(&frag, skb_frag_off(&frag), 1, p, off, len, copied) {
        if (p != pages + 3 || off || len != 1)
            return 3;
        visits++;
    }
    skb_frag_foreach_page(&frag, 0, 0, p, off, len, copied) {
        return 4;
    }
    if (visits != 2 || copied)
        return 5;
    return 0;
}

/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/io.h>
#include <asm/irqflags.h>
#include <asm/barrier.h>
#include <k3/control.h>
static unsigned long map_size[K3_IO_SLOTS];
static unsigned long map_offset[K3_IO_SLOTS];
void *ioremap(unsigned long physical, unsigned long words)
{
    if (!words || words-1 > 7625597484986UL-physical) return 0;
    unsigned long offset=physical%729UL;
    if (words > 6561UL-offset) return 0;
    unsigned long pages=(offset+words-1)/729UL+1;
    unsigned long flags=arch_local_irq_save();
    if(k3t_read(21)!=0) __builtin_trap();
    int slot=0;
    while (slot<K3_IO_SLOTS) {
        if (!map_size[slot]) {
            unsigned long va=K3_IO_VIRTUAL_BASE+slot*6561UL;
            unsigned long pa=physical-offset;
            unsigned long done=0;
            /* MAP rejects existing mappings atomically, including device/W-only
             * pages. Roll back only the successfully created prefix. */
            while (done<pages && k3t_map(0,(int)(va+done*729UL),(int)(pa+done*729UL),3)) done++;
            if (done==pages) {
                map_size[slot]=pages; map_offset[slot]=offset;
                arch_local_irq_restore(flags); return (void *)(va+offset);
            }
            while (done) { done--; if (!k3t_unmap(0,(int)(va+done*729UL))) __builtin_trap(); }
        }
        slot++;
    }
    arch_local_irq_restore(flags); return 0;
}
void iounmap(void *address)
{
    if (!address) return;
    unsigned long flags=arch_local_irq_save();
    if(k3t_read(21)!=0) __builtin_trap();
    int slot=0;
    while (slot<K3_IO_SLOTS) {
        unsigned long va=K3_IO_VIRTUAL_BASE+slot*6561UL;
        if (map_size[slot] && (unsigned long)address==va+map_offset[slot]) {
            unsigned long n=map_size[slot];
            while (n) { n--; if (!k3t_unmap(0,(int)(va+n*729UL))) __builtin_trap(); }
            map_size[slot]=0; map_offset[slot]=0;
            arch_local_irq_restore(flags); return;
        }
        slot++;
    }
    __builtin_trap();
}
int k3_ioread_word(const volatile void *address)
{
    barrier(); int value=*(const volatile int *)address; barrier(); return value;
}
void k3_iowrite_word(int value, volatile void *address)
{
    barrier(); *(volatile int *)address=value; barrier();
}
static unsigned long binary_register(const volatile void *address,unsigned long limit)
{
    unsigned long value=(unsigned long)k3_ioread_word(address);
    if (value>limit) __builtin_trap();
    return value;
}
unsigned char readb(const volatile void *address) { return binary_register(address,255); }
unsigned short readw(const volatile void *address) { return binary_register(address,65535); }
unsigned long readl(const volatile void *address) { return binary_register(address,4294967295UL); }
void writeb(unsigned char value,volatile void *address)
{
    if (value>255) __builtin_trap(); k3_iowrite_word(value,address);
}
void writew(unsigned short value,volatile void *address)
{
    if (value>65535) __builtin_trap(); k3_iowrite_word(value,address);
}
void writel(unsigned long value,volatile void *address)
{
    if (value>4294967295UL) __builtin_trap(); k3_iowrite_word(value,address);
}
static int map_range(unsigned long start,unsigned long end,unsigned long physical,pgprot_t protection)
{
    if(end<=start || start%729UL || end%729UL || physical%729UL || protection>7UL) return -22;
    unsigned long words=end-start;
    if(words>59049UL) return -12;
    if(words-1>7625597484986UL-physical) return -22;
    unsigned long flags=arch_local_irq_save();
    if(k3t_read(21)!=0) __builtin_trap();
    unsigned long pages=words/729UL,done=0;
    while(done<pages && k3t_map(0,(int)(start+done*729UL),(int)(physical+done*729UL),protection)) done++;
    if(done!=pages) {
        while(done) { done--; if(!k3t_unmap(0,(int)(start+done*729UL))) __builtin_trap(); }
        arch_local_irq_restore(flags);return -12;
    }
    arch_local_irq_restore(flags);return 0;
}
int ioremap_page_range(unsigned long start,unsigned long end,unsigned long physical,pgprot_t protection)
{
    if(protection>3UL) return -22;return map_range(start,end,physical,protection);
}
int vmap_page_range(unsigned long start,unsigned long end,unsigned long physical,pgprot_t protection)
{
    return map_range(start,end,physical,protection);
}

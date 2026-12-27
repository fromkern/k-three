// SPDX-License-Identifier: EUPL-1.2
/* T27X v1. Fixed-address native words, split RX / RW at a page boundary.
 * Linux runs NOMMU. Each mm owns its physical pages through the Linux
 * allocator and maps them in a separate reference-MMU address space. */
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/binfmts.h>
#include <linux/uaccess.h>
#include <asm/k3_user.h>
#include <asm/k3_context.h>

#define K3_MAX_PAGES 729
#define K3_STACK_PAGES 27

struct k3_header {
    long magic[4];
    long version;
    unsigned long base, entry, text, stored, memory;
};

struct k3_user_image {
    unsigned int count;
    struct page *pages[K3_MAX_PAGES + K3_STACK_PAGES];
};

static struct linux_binfmt k3_format;

void k3_free_image(struct k3_user_image *image)
{
    if (image) {
        while (image->count)
            put_page(image->pages[--image->count]);
        kfree(image);
    }
}

/* NOMMU dup_mmap copies the executable reference, but T27X mappings
 * belong to the ASID, outside the VMA tree. The new task is not runnable
 * yet. Its mm owns every acquired page even if the next mapping fails. */
int k3_copy_image(struct mm_struct *mm, const struct mm_struct *old)
{
    mm_context_t *ctx = &mm->context;
    struct k3_user_image *src = old->context.image;
    struct k3_user_image *dst;
    unsigned long base = old->start_code;
    unsigned long pages = PAGE_ALIGN(old->start_brk - base) / PAGE_SIZE;

    if (!src || !ctx->root.asid || ctx->owner != ctx || ctx->image ||
        ctx->root.asid == old->context.root.asid || !pages ||
        pages > K3_MAX_PAGES || src->count != pages + K3_STACK_PAGES)
        return -EINVAL;
    dst = kzalloc(sizeof(*dst), GFP_KERNEL);
    if (!dst)
        return -ENOMEM;
    ctx->image = dst;
    for (unsigned long i = 0; i < src->count; i++) {
        /* Leave the guard page below the downward stack unmapped. */
        unsigned long va = base + (i < pages ? i : i + 1) * PAGE_SIZE;
        struct page *page = src->pages[i];
        bool text = va < old->end_code;
        pte_t pte;

        if (text) {
            get_page(page);
        } else {
            page = alloc_page(GFP_KERNEL);
            if (!page)
                return -ENOMEM;
            copy_page(page_address(page), page_address(src->pages[i]));
        }
        dst->pages[dst->count++] = page;
        if (!k3_pte_make(page_to_pfn(page), text ? 13UL : PAGE_SHARED, &pte) ||
            !k3_pte_apply(ctx->root.asid, va, &pte))
            return -ENOMEM;
    }
    return 0;
}

static int k3_load_pages(struct linux_binprm *bprm, const struct k3_header *h,
                         unsigned long stack)
{
    mm_context_t *ctx = &bprm->mm->context;
    struct k3_user_image *image;
    unsigned long pages = PAGE_ALIGN(h->memory) / PAGE_SIZE;
    unsigned long left = h->stored;
    loff_t pos = { sizeof(*h), 0 };

    if (!ctx->root.asid || ctx->owner != ctx || ctx->image)
        return -EINVAL;
    image = kzalloc(sizeof(*image), GFP_KERNEL);
    if (!image)
        return -ENOMEM;
    /* mmput on failed exec drops all mappings before freeing these pages. */
    ctx->image = image;
    for (unsigned long i = 0; i < pages + K3_STACK_PAGES; i++) {
        unsigned long va = i < pages ? h->base + i * PAGE_SIZE :
                           stack + (i - pages) * PAGE_SIZE;
        pgprot_t prot = i * PAGE_SIZE < h->text ? 13UL : PAGE_SHARED;
        struct page *page = alloc_page(GFP_KERNEL);
        pte_t pte;
        long *dst;
        size_t n = left < PAGE_SIZE ? left : PAGE_SIZE;

        if (!page)
            return -ENOMEM;
        image->pages[image->count++] = page;
        dst = page_address(page);
        if (n < PAGE_SIZE)
            clear_page(dst);
        while (n) {
            ssize_t done = kernel_read(bprm->file, dst, n, &pos);

            if (done <= 0)
                return done ? done : -ENOEXEC;
            dst += done;
            left -= done;
            n -= done;
        }
        if (!k3_pte_make(page_to_pfn(page), prot, &pte) ||
            !k3_pte_apply(ctx->root.asid, va, &pte))
            return -ENOMEM;
    }
    return 0;
}

/* Build normal, terminated pointer vectors below the NOMMU argument
 * strings. The user SP points below the vectors on a downward stack. */
static int k3_vector(unsigned long vector, int count, unsigned long *next,
                     unsigned long limit)
{
    unsigned long *slots = (unsigned long *)vector;
    unsigned long pos = *next;

    for (int i = 0; i < count; i++) {
        long c;

        if (put_user(pos, slots + i))
            return -EFAULT;
        do {
            if (pos >= limit || get_user(c, (long *)pos))
                return -EFAULT;
            pos++;
        } while (c);
    }
    *next = pos;
    return put_user(0UL, slots + count);
}

static int k3_load_binary(struct linux_binprm *bprm)
{
    const struct k3_header *h = (const struct k3_header *)bprm->buf;
    loff_t length = i_size_read(file_inode(bprm->file));
    struct mm_struct *mm;
    unsigned long stack, top, strings, sp, envp;
    int err;

    if (h->magic[0] != 'T' || h->magic[1] != '2' || h->magic[2] != '7' ||
        h->magic[3] != 'X' || h->version != 1 || !h->base ||
        h->base % PAGE_SIZE || h->base > ULONG_MAX - 1594323UL ||
        !h->text || h->text % PAGE_SIZE || h->text > h->stored ||
        h->stored > h->memory || h->memory > K3_MAX_PAGES * PAGE_SIZE ||
        h->entry < h->base || h->entry - h->base >= h->text ||
        length.high || length.low != sizeof(*h) + h->stored)
        return -ENOEXEC;
    if (bprm->argc < 0 || bprm->envc < 0 ||
        bprm->p > MAX_ARG_PAGES * PAGE_SIZE ||
        MAX_ARG_PAGES * PAGE_SIZE - bprm->p + bprm->argc + bprm->envc + 2 >
            (K3_STACK_PAGES - 1) * PAGE_SIZE)
        return -E2BIG;
    /* One unmapped guard page separates the heap and the stack. */
    stack = h->base + PAGE_ALIGN(h->memory) + PAGE_SIZE;
    top = stack + K3_STACK_PAGES * PAGE_SIZE;
    err = k3_load_pages(bprm, h, stack);
    if (err)
        return err;
    err = begin_new_exec(bprm);
    if (err)
        return err;
    setup_new_exec(bprm);
    set_binfmt(&k3_format);
    mm = current->mm;
    mm->start_code = h->base;
    mm->end_code = h->base + h->text;
    mm->start_data = mm->end_code;
    mm->end_data = h->base + h->stored;
    mm->start_brk = h->base + h->memory;
    mm->brk = mm->start_brk;
    mm->context.end_brk = stack - PAGE_SIZE;
    strings = top;
    err = transfer_args_to_stack(bprm, &strings);
    if (err)
        return err;
    envp = strings - bprm->envc - 1;
    sp = envp - bprm->argc - 1;
    mm->start_stack = sp;
    mm->arg_start = strings;
    err = k3_vector(sp, bprm->argc, &strings, top);
    if (err)
        return err;
    mm->arg_end = strings;
    mm->env_start = strings;
    err = k3_vector(envp, bprm->envc, &strings, top);
    if (err)
        return err;
    mm->env_end = strings;
    finalize_exec(bprm);
    k3_start_thread(h->entry, sp, bprm->argc, sp, envp);
    return 0;
}

static int __init k3_register_binfmt(void)
{
    k3_format.load_binary = k3_load_binary;
    register_binfmt(&k3_format);
    return 0;
}
fs_initcall(k3_register_binfmt);

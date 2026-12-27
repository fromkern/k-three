#include "memory.h"

#include <stdlib.h>
#include <string.h>

struct k3_mapping {
    uint64_t vpn, pfn;
    uint32_t asid;
    unsigned flags;
    struct k3_mapping *next;
};
struct k3_frame {
    uint64_t pfn;
    struct k3_frame *next;
    bt_word words[729];
};
struct k3_space {
    uint32_t asid;
    struct k3_space *next;
};

bool k3_address_from_value(int64_t value, k3_addr *out)
{
    if (out == NULL || value < K3_WORD_MIN || value > K3_WORD_MAX) return false;
    *out = value < 0 ? (k3_addr)((int64_t)K3_ADDRESS_SPACE_WORDS + value) : (k3_addr)value;
    return true;
}

bool k3_address_to_value(k3_addr address, int64_t *out)
{
    if (out == NULL || address > K3_ADDRESS_MAX) return false;
    *out = address <= (k3_addr)K3_WORD_MAX ? (int64_t)address :
        (int64_t)address - (int64_t)K3_ADDRESS_SPACE_WORDS;
    return true;
}

bool k3_address_range(k3_addr base, uint64_t count)
{
    return base <= K3_ADDRESS_MAX && count <= K3_ADDRESS_SPACE_WORDS - base;
}

bool k3_address_add(k3_addr base, int64_t delta, k3_addr *out)
{
    if (base > K3_ADDRESS_MAX || out == NULL) return false;
    if (delta < 0) {
        uint64_t magnitude = (uint64_t)(-(delta + 1)) + 1;
        if (magnitude > base) return false;
        *out = base - magnitude;
    } else {
        if ((uint64_t)delta > K3_ADDRESS_MAX - base) return false;
        *out = base + (uint64_t)delta;
    }
    return true;
}

static size_t hash(uint32_t asid, uint64_t page)
{
    return (size_t)((page ^ ((uint64_t)asid * UINT64_C(2654435761))) % K3_MEMORY_BUCKETS);
}

static k3_mapping *mapping(const k3_memory *mem, uint32_t asid, uint64_t vpn)
{
    for (k3_mapping *m = mem->maps[hash(asid, vpn)]; m; m = m->next)
        if (m->asid == asid && m->vpn == vpn) return m;
    return NULL;
}

static k3_frame *frame(const k3_memory *mem, uint64_t pfn)
{
    for (k3_frame *f = mem->frames[hash(0, pfn)]; f; f = f->next)
        if (f->pfn == pfn) return f;
    return NULL;
}

static k3_resident *resident_slot(k3_memory *mem, uint32_t asid, uint64_t vpn)
{
    return &mem->resident[(vpn ^ asid) % K3_RESIDENT_SLOTS];
}

static void forget_mapping(k3_memory *mem, const k3_mapping *m)
{
    k3_resident *slot = resident_slot(mem, m->asid, m->vpn);
    if (slot->map == m) *slot = (k3_resident){0};
}

bt_word *k3_memory_resident(k3_memory *mem, uint32_t asid, k3_addr va,
                            unsigned access, bool user, k3_addr *pa)
{
    if (va > K3_ADDRESS_MAX) return NULL;
    uint64_t vpn = va / K3_PAGE_WORDS;
    k3_resident *slot = resident_slot(mem, asid, vpn);
    k3_mapping *m = slot->map;
    if (!m || m->vpn != vpn || m->asid != asid) {
        m = mapping(mem, asid, vpn);
        if (!m) return NULL;
        k3_frame *f = frame(mem, m->pfn);
        if (!f) return NULL;
        *slot = (k3_resident){m, f};
    }
    /* Protect updates the live mapping. Remap and unmap invalidate its
     * only slot before reclaim can release the last alias of a frame. */
    unsigned required = access | (user ? K3_MEM_USER : 0);
    if ((m->flags & required) != required) return NULL;
    *pa = m->pfn * K3_PAGE_WORDS + va % K3_PAGE_WORDS;
    return &slot->frame->words[va % K3_PAGE_WORDS];
}

static void *allocate(k3_memory *mem, size_t size)
{
    if (size > mem->limit - mem->bytes) return NULL;
    void *p = calloc(1, size);
    if (p) mem->bytes += size;
    return p;
}

static void release(k3_memory *mem, void *p, size_t size)
{
    if (p) { free(p); mem->bytes -= size; }
}

void k3_memory_init(k3_memory *mem)
{
    memset(mem, 0, sizeof(*mem));
    mem->limit = K3_MEMORY_DEFAULT_LIMIT;
}

void k3_memory_destroy(k3_memory *mem)
{
    for (size_t i = 0; i < K3_MEMORY_BUCKETS; ++i) {
        while (mem->maps[i]) {
            k3_mapping *m = mem->maps[i]; mem->maps[i] = m->next; free(m);
        }
        while (mem->frames[i]) {
            k3_frame *f = mem->frames[i]; mem->frames[i] = f->next; free(f);
        }
    }
    while (mem->spaces) {
        k3_space *s = mem->spaces; mem->spaces = s->next; free(s);
    }
    memset(mem, 0, sizeof(*mem));
}

bool k3_memory_limit(k3_memory *mem, size_t bytes)
{
    if (bytes < mem->bytes) return false;
    mem->limit = bytes;
    return true;
}

bool k3_memory_has_space(const k3_memory *mem, uint32_t asid)
{
    for (k3_space *s = mem->spaces; s; s = s->next) if (s->asid == asid) return true;
    return false;
}

bool k3_memory_space(k3_memory *mem, uint32_t asid)
{
    if (k3_memory_has_space(mem, asid)) return false;
    k3_space *s = allocate(mem, sizeof(*s));
    if (!s) return false;
    s->asid = asid; s->next = mem->spaces; mem->spaces = s;
    return true;
}

static bool flags_valid(unsigned flags)
{
    return (flags & ~(unsigned)(K3_MEM_RWX | K3_MEM_USER)) == 0;
}

bool k3_memory_map(k3_memory *mem, uint32_t asid, k3_addr va, k3_addr pa, unsigned flags)
{
    if (!k3_address_range(va, K3_PAGE_WORDS) || !k3_address_range(pa, K3_PAGE_WORDS) ||
        va % K3_PAGE_WORDS || pa % K3_PAGE_WORDS || !flags_valid(flags) ||
        !k3_memory_has_space(mem, asid) || mapping(mem, asid, va / K3_PAGE_WORDS)) return false;
    k3_mapping *m = allocate(mem, sizeof(*m));
    if (!m) return false;
    m->asid = asid; m->vpn = va / K3_PAGE_WORDS;
    m->pfn = pa / K3_PAGE_WORDS; m->flags = flags;
    size_t h = hash(asid, m->vpn); m->next = mem->maps[h]; mem->maps[h] = m;
    ++mem->mapping_count;
    return true;
}

static void reclaim(k3_memory *mem, uint64_t pfn)
{
    for (size_t i = 0; i < K3_MEMORY_BUCKETS; ++i)
        for (k3_mapping *m = mem->maps[i]; m; m = m->next) if (m->pfn == pfn) return;
    size_t h = hash(0, pfn);
    for (k3_frame **p = &mem->frames[h]; *p; p = &(*p)->next) {
        if ((*p)->pfn == pfn) {
            k3_frame *f = *p; *p = f->next;
            release(mem, f, sizeof(*f)); --mem->frame_count; return;
        }
    }
}

bool k3_memory_remap(k3_memory *mem, uint32_t asid, k3_addr va, k3_addr pa, unsigned flags)
{
    if (!k3_address_range(va, K3_PAGE_WORDS) || !k3_address_range(pa, K3_PAGE_WORDS) ||
        va % K3_PAGE_WORDS || pa % K3_PAGE_WORDS || !flags_valid(flags)) return false;
    k3_mapping *m = mapping(mem, asid, va / K3_PAGE_WORDS);
    if (!m) return k3_memory_map(mem, asid, va, pa, flags);
    uint64_t old = m->pfn;
    forget_mapping(mem, m);
    m->pfn = pa / K3_PAGE_WORDS; m->flags = flags;
    reclaim(mem, old);
    return true;
}

bool k3_memory_unmap(k3_memory *mem, uint32_t asid, k3_addr va)
{
    if (va > K3_ADDRESS_MAX || va % K3_PAGE_WORDS) return false;
    size_t h = hash(asid, va / K3_PAGE_WORDS);
    for (k3_mapping **p = &mem->maps[h]; *p; p = &(*p)->next) {
        if ((*p)->asid == asid && (*p)->vpn == va / K3_PAGE_WORDS) {
            k3_mapping *m = *p; uint64_t pfn = m->pfn; *p = m->next;
            forget_mapping(mem, m);
            release(mem, m, sizeof(*m)); --mem->mapping_count; reclaim(mem, pfn); return true;
        }
    }
    return false;
}

bool k3_memory_drop_space(k3_memory *mem, uint32_t asid)
{
    if (!k3_memory_has_space(mem, asid)) return false;
    for (size_t i = 0; i < K3_MEMORY_BUCKETS; ++i) {
        k3_mapping *m = mem->maps[i];
        while (m) {
            k3_mapping *next = m->next;
            if (m->asid == asid) k3_memory_unmap(mem, asid, m->vpn * K3_PAGE_WORDS);
            m = next;
        }
    }
    for (k3_space **s = &mem->spaces; *s; s = &(*s)->next) if ((*s)->asid == asid) {
        k3_space *old = *s; *s = old->next; release(mem, old, sizeof(*old)); break;
    }
    return true;
}

bool k3_memory_protect(k3_memory *mem, uint32_t asid, k3_addr va, unsigned flags)
{
    if (va > K3_ADDRESS_MAX || va % K3_PAGE_WORDS || !flags_valid(flags)) return false;
    k3_mapping *m = mapping(mem, asid, va / K3_PAGE_WORDS);
    if (!m) return false;
    m->flags = flags; return true;
}

bool k3_memory_translate(const k3_memory *mem, uint32_t asid, k3_addr va,
                         unsigned access, bool user, k3_addr *pa, k3_page_fault *fault)
{
    k3_page_fault f = {.address = va, .physical = K3_ADDRESS_SPACE_WORDS,
        .asid = asid, .access = access, .user = user, .cause = K3_FAULT_NONE};
    if (va > K3_ADDRESS_MAX) f.cause = K3_FAULT_ADDRESS;
    else {
        k3_mapping *m = mapping(mem, asid, va / K3_PAGE_WORDS);
        if (!m) f.cause = K3_FAULT_UNMAPPED;
        else {
            f.physical = m->pfn * K3_PAGE_WORDS + va % K3_PAGE_WORDS;
            if ((m->flags & access) != access || (user && !(m->flags & K3_MEM_USER)))
                f.cause = K3_FAULT_PERMISSION;
        }
    }
    if (fault) *fault = f;
    if (f.cause != K3_FAULT_NONE) return false;
    if (pa) *pa = f.physical;
    return true;
}

bool k3_memory_read_physical(const k3_memory *mem, k3_addr pa, bt_word *out)
{
    if (!out || pa > K3_ADDRESS_MAX) return false;
    k3_frame *f = frame(mem, pa / K3_PAGE_WORDS);
    if (f) *out = f->words[pa % K3_PAGE_WORDS]; else bt_word_zero(out);
    return true;
}

static bool write_batch(k3_memory *mem, uint32_t asid, k3_addr base,
                          const bt_word *words, size_t count, bool user, bool provision)
{
    if ((!words && count) || !k3_address_range(base, count) ||
        !k3_memory_has_space(mem, asid)) return false;
    for (size_t i = 0; i < count; ++i) if (!bt_valid(words[i].t, K3_TRITS)) return false;
    k3_mapping *pending_maps = NULL;
    k3_frame *pending_frames = NULL;
    if (count) {
        uint64_t last = (base + count - 1) / K3_PAGE_WORDS;
        for (uint64_t vpn = base / K3_PAGE_WORDS; vpn <= last; ++vpn) {
            k3_mapping *m = mapping(mem, asid, vpn);
            if (!m) {
                /* Secondary spaces require explicit physical ownership/mappings. */
                if (!provision || asid != 0) goto fail;
                m = allocate(mem, sizeof(*m));
                if (!m) goto fail;
                m->vpn = vpn; m->pfn = vpn; m->asid = asid;
                m->flags = K3_MEM_RWX | K3_MEM_USER;
                m->next = pending_maps; pending_maps = m;
            }
            if (!(m->flags & K3_MEM_W) || (user && !(m->flags & K3_MEM_USER))) goto fail;
            if (!frame(mem, m->pfn)) {
                k3_frame *f;
                for (f = pending_frames; f; f = f->next) if (f->pfn == m->pfn) break;
                if (!f) {
                    f = allocate(mem, sizeof(*f));
                    if (!f) goto fail;
                    f->pfn = m->pfn; f->next = pending_frames; pending_frames = f;
                }
            }
        }
    }
    while (pending_maps) {
        k3_mapping *m = pending_maps; pending_maps = m->next;
        size_t h = hash(asid, m->vpn); m->next = mem->maps[h]; mem->maps[h] = m;
        ++mem->mapping_count;
    }
    while (pending_frames) {
        k3_frame *f = pending_frames; pending_frames = f->next;
        size_t h = hash(0, f->pfn); f->next = mem->frames[h]; mem->frames[h] = f;
        ++mem->frame_count;
    }
    for (size_t i = 0; i < count; ++i) {
        k3_addr va = base + i;
        k3_mapping *m = mapping(mem, asid, va / K3_PAGE_WORDS);
        frame(mem, m->pfn)->words[va % K3_PAGE_WORDS] = words[i];
    }
    return true;
fail:
    while (pending_maps) { k3_mapping *m = pending_maps; pending_maps = m->next; release(mem, m, sizeof(*m)); }
    while (pending_frames) { k3_frame *f = pending_frames; pending_frames = f->next; release(mem, f, sizeof(*f)); }
    return false;
}

bool k3_memory_write(k3_memory *mem, uint32_t asid, k3_addr va,
                      const bt_word *words, size_t count, bool user)
{
    return write_batch(mem, asid, va, words, count, user, false);
}

bool k3_memory_load(k3_memory *mem, uint32_t asid, k3_addr va,
                     const bt_word *words, size_t count)
{
    return write_batch(mem, asid, va, words, count, false, true);
}

size_t k3_memory_mapped_words(const k3_memory *mem, uint32_t asid)
{
    size_t n = 0;
    for (size_t i = 0; i < K3_MEMORY_BUCKETS; ++i)
        for (k3_mapping *m = mem->maps[i]; m; m = m->next) if (m->asid == asid) ++n;
    return n * (size_t)K3_PAGE_WORDS;
}

bool k3_memory_next_mapping(const k3_memory *mem, uint32_t asid, uint64_t *cursor, k3_addr *va)
{
    uint64_t best = K3_ADDRESS_SPACE_WORDS / K3_PAGE_WORDS;
    for (size_t i = 0; i < K3_MEMORY_BUCKETS; ++i)
        for (k3_mapping *m = mem->maps[i]; m; m = m->next)
            if (m->asid == asid && m->vpn >= *cursor && m->vpn < best) best = m->vpn;
    if (best == K3_ADDRESS_SPACE_WORDS / K3_PAGE_WORDS) return false;
    *cursor = best + 1; *va = best * K3_PAGE_WORDS;
    return true;
}

bool k3_memory_page_flags(const k3_memory *mem, uint32_t asid, k3_addr va, unsigned *flags)
{
    if (!flags || va > K3_ADDRESS_MAX) return false;
    k3_mapping *m = mapping(mem, asid, va / K3_PAGE_WORDS);
    if (!m) return false;
    *flags = m->flags;
    return true;
}

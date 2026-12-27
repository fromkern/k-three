#ifndef K3_MEMORY_H
#define K3_MEMORY_H

#include "ternary.h"

#define K3_ADDRESS_SPACE_WORDS UINT64_C(7625597484987)
#define K3_ADDRESS_MAX (K3_ADDRESS_SPACE_WORDS - 1)
#define K3_PAGE_WORDS UINT64_C(729)
#define K3_MEMORY_BUCKETS 257
#define K3_RESIDENT_SLOTS 64
#define K3_MEMORY_DEFAULT_LIMIT (64u * 1024u * 1024u)

typedef uint64_t k3_addr;

enum {
    K3_MEM_R = 1u, K3_MEM_W = 2u, K3_MEM_X = 4u, K3_MEM_USER = 8u,
    K3_MEM_RWX = K3_MEM_R | K3_MEM_W | K3_MEM_X
};

typedef enum k3_fault_cause {
    K3_FAULT_NONE, K3_FAULT_ADDRESS, K3_FAULT_UNMAPPED,
    K3_FAULT_PERMISSION, K3_FAULT_LIMIT, K3_FAULT_DEVICE
} k3_fault_cause;

typedef struct k3_page_fault {
    k3_addr address;
    k3_addr physical;
    uint32_t asid;
    unsigned access;
    bool user;
    k3_fault_cause cause;
} k3_page_fault;

typedef struct k3_mapping k3_mapping;
typedef struct k3_frame k3_frame;
typedef struct k3_space k3_space;
typedef struct k3_resident {
    k3_mapping *map;
    k3_frame *frame;
} k3_resident;
typedef struct k3_memory {
    k3_mapping *maps[K3_MEMORY_BUCKETS];
    k3_frame *frames[K3_MEMORY_BUCKETS];
    k3_space *spaces;
    size_t bytes;
    size_t limit;
    size_t mapping_count;
    size_t frame_count;
    /* Non-owning lookup hints. No additional mappings or backing frames. */
    k3_resident resident[K3_RESIDENT_SLOTS];
} k3_memory;

bool k3_address_from_value(int64_t value, k3_addr *out);
bool k3_address_to_value(k3_addr address, int64_t *out);
bool k3_address_range(k3_addr base, uint64_t count);
bool k3_address_add(k3_addr base, int64_t delta, k3_addr *out);

void k3_memory_init(k3_memory *mem);
void k3_memory_destroy(k3_memory *mem);
bool k3_memory_limit(k3_memory *mem, size_t bytes);
bool k3_memory_space(k3_memory *mem, uint32_t asid);
bool k3_memory_has_space(const k3_memory *mem, uint32_t asid);
bool k3_memory_drop_space(k3_memory *mem, uint32_t asid);
bool k3_memory_map(k3_memory *mem, uint32_t asid, k3_addr va, k3_addr pa, unsigned flags);
bool k3_memory_remap(k3_memory *mem, uint32_t asid, k3_addr va, k3_addr pa, unsigned flags);
bool k3_memory_unmap(k3_memory *mem, uint32_t asid, k3_addr va);
bool k3_memory_protect(k3_memory *mem, uint32_t asid, k3_addr va, unsigned flags);
bool k3_memory_translate(const k3_memory *mem, uint32_t asid, k3_addr va,
                         unsigned access, bool user, k3_addr *pa, k3_page_fault *fault);
bool k3_memory_read_physical(const k3_memory *mem, k3_addr pa, bt_word *out);
/* Resolve a backed cell for the current access only. The VM must still
 * check physical devices and the user window before touching the cell. */
bt_word *k3_memory_resident(k3_memory *mem, uint32_t asid, k3_addr va,
                            unsigned access, bool user, k3_addr *pa);
/* Atomic RAM writes: allocate all absent frames before changing any words. */
bool k3_memory_write(k3_memory *mem, uint32_t asid, k3_addr va,
                      const bt_word *words, size_t count, bool user);
/* Supervisor loader: provision missing identity mappings, preserving existing permissions. */
bool k3_memory_load(k3_memory *mem, uint32_t asid, k3_addr base,
                     const bt_word *words, size_t count);
bool k3_memory_page_flags(const k3_memory *mem, uint32_t asid, k3_addr va, unsigned *flags);
bool k3_memory_next_mapping(const k3_memory *mem, uint32_t asid, uint64_t *cursor, k3_addr *va);
size_t k3_memory_mapped_words(const k3_memory *mem, uint32_t asid);

#endif

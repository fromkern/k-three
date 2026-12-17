/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/hashtable.h>

static DEFINE_HASHTABLE(bucket, 3);
static DECLARE_HASHTABLE(workers, 6);
static DECLARE_HASHTABLE(single, 0);
_Static_assert(HASH_BITS(bucket) == 3 && HASH_SIZE(bucket) == 27);
_Static_assert(HASH_BITS(workers) == 6 && HASH_SIZE(workers) == 729);
_Static_assert(HASH_BITS(single) == 0 && HASH_SIZE(single) == 1);

int k3_hash_ops(void);
int k3_hash_ops(void)
{
    struct item { struct hlist_node node; } record = { 0 }, *found;
    unsigned int matches = 0;
    unsigned long key = 0UL - 1UL;
    unsigned long slot = hash_long(key, 3);
    if (slot >= HASH_SIZE(bucket) || !hash_empty(bucket))
        return 1;
    hash_add(bucket, &record.node, key);
    if (bucket[slot].first != &record.node || !hash_hashed(&record.node))
        return 2;
    hash_for_each_possible(bucket, found, node, key) {
        if (found != &record)
            return 4;
        matches++;
    }
    if (matches != 1)
        return 5;
    hash_del(&record.node);
    if (hash_hashed(&record.node) || !hash_empty(bucket))
        return 3;
    return 0;
}

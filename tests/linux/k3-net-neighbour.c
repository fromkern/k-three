/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/neighbour.h>

static unsigned char record[sizeof(struct neighbour) + 16];

int k3_net_neighbour(void);
int k3_net_neighbour(void)
{
    struct neighbour *entry = (struct neighbour *)record;
    unsigned char key[16];
    int i, notify = 0;
    u32 hash = k3_put_be32(4294967295UL);

    for (i = 0; i < 16; i++) {
        key[i] = 255 - i;
        entry->primary_key[i].octets[0] = key[i];
    }
    if (!neigh_key_eq32(entry, key) || !neigh_key_eq128(entry, key)) return 101;
    for (i = 0; i < 16; i++) {
        key[i]--;
        if (neigh_key_eq128(entry, key) || neigh_key_eq32(entry, key) != (i >= 4))
            return 102;
        key[i]++;
    }
    if (k3_neigh_bucket(hash, 3) != 3 || k3_neigh_bucket(hash, 5) != 29 ||
        k3_neigh_bucket(hash, 8) != 791) return 103;
    if (!k3_nud_has(NUD_REACHABLE, NUD_CONNECTED) ||
        !k3_nud_has(NUD_PERMANENT, NUD_CONNECTED) ||
        !k3_nud_has(NUD_NOARP, NUD_CONNECTED) ||
        k3_nud_has(NUD_DELAY, NUD_CONNECTED) ||
        k3_nud_has(NUD_INCOMPLETE, NUD_VALID) ||
        !k3_nud_has(NUD_STALE, NUD_VALID)) return 104;
    entry->flags = NTF_STICKY;
    neigh_update_is_router(entry, NEIGH_UPDATE_F_ISROUTER, &notify);
    if (!notify || entry->flags != (NTF_STICKY | NTF_ROUTER)) return 105;
    notify = 0;
    neigh_update_is_router(entry, NEIGH_UPDATE_F_ISROUTER, &notify);
    if (notify) return 106;
    neigh_update_is_router(entry, 0, &notify);
    if (!notify || entry->flags != NTF_STICKY) return 107;
    return 0;
}

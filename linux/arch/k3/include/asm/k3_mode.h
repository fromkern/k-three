/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_MODE_H
#define K3_MODE_H
/* Linux mode_t is an external octal number. Preserve type and special
 * bits when applying the nine permission bits of a process umask. */
static inline unsigned short k3_mode_strip(unsigned short mode, unsigned short mask)
{
    unsigned int weight;
    for (weight = 1; weight <= 0400; weight *= 2)
        if ((mask / weight) % 2 && (mode / weight) % 2)
            mode -= weight;
    return mode;
}
#endif

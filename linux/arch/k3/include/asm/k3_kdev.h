/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_KDEV_H
#define K3_NATIVE_KDEV_H

#include <asm/k3_wire.h>

/* dev_t is one native cell. Keep Linux's dense numbering so adding one
 * at the end of a minor range reaches the next major. No bitwise mask or
 * native shift can extract these fields on T27. MKDEV must work in enums.
 */
#define K3_MINOR_COUNT 1048576U
#define MINORMASK (K3_MINOR_COUNT - 1U)
#define MAJOR(dev) ((unsigned int)((dev_t)(dev) / K3_MINOR_COUNT))
#define MINOR(dev) ((unsigned int)((dev_t)(dev) % K3_MINOR_COUNT))
#define MKDEV(ma, mi) ((dev_t)(ma) * K3_MINOR_COUNT + (dev_t)(mi))

static inline bool old_valid_dev(dev_t dev)
{
    return MAJOR(dev) < 256U && MINOR(dev) < 256U;
}

static inline u16 old_encode_dev(dev_t dev)
{
    u16 field = { 0 };
    if (!old_valid_dev(dev) ||
        !k3_wire_put(field.octets, 2, 0, 16, MAJOR(dev) * 256U + MINOR(dev)))
        __builtin_trap();
    return field;
}

static inline dev_t old_decode_dev(u16 field)
{
    unsigned long value;
    if (!k3_wire_get(field.octets, 2, 0, 16, &value)) __builtin_trap();
    return MKDEV(value / 256U, value % 256U);
}

/* init_mknod and the mknod system call take an unsigned numeric argument.
 * The external layout is low minor (8), major (12), high minor (12).
 * File fields use explicit octet records even when the number fits a cell.
 */
static inline unsigned int new_encode_dev(dev_t dev)
{
    unsigned int minor = MINOR(dev);
    if (MAJOR(dev) >= 4096U) __builtin_trap();
    return minor % 256U + MAJOR(dev) * 256U + (minor / 256U) * 1048576U;
}

static inline dev_t new_decode_dev(unsigned int value)
{
    if (value > 4294967295U) __builtin_trap();
    return MKDEV(value / 256U % 4096U, value % 256U + (value / 1048576U) * 256U);
}

static inline u32 k3_new_dev_field(dev_t dev)
{
    u32 field = { 0 };
    if (!k3_wire_put(field.octets, 4, 0, 32, new_encode_dev(dev))) __builtin_trap();
    return field;
}

static inline bool k3_read_dev_field(const u32 *field, dev_t *dev)
{
    unsigned long value;
    if (!k3_wire_get(field->octets, 4, 0, 32, &value)) return false;
    *dev = new_decode_dev(value);
    return true;
}

static inline u64 huge_encode_dev(dev_t dev)
{
    u64 field = { 0 };
    if (!k3_wire_put(field.octets, 8, 0, 32, new_encode_dev(dev))) __builtin_trap();
    return field;
}

static inline dev_t huge_decode_dev(u64 field)
{
    /* Linux discards the upper half on conversion to the new format.
     * The codec still validates all eight octets before extracting it. */
    unsigned long value;
    if (!k3_wire_get(field.octets, 8, 0, 32, &value)) __builtin_trap();
    return new_decode_dev(value);
}

static inline int sysv_valid_dev(dev_t dev)
{
    return MAJOR(dev) < 16384U && MINOR(dev) < 262144U;
}

static inline u32 sysv_encode_dev(dev_t dev)
{
    u32 field = { 0 };
    if (!sysv_valid_dev(dev) ||
        !k3_wire_put(field.octets, 4, 0, 32, MAJOR(dev) * 262144U + MINOR(dev)))
        __builtin_trap();
    return field;
}

static inline unsigned sysv_major(u32 field)
{
    unsigned long value;
    if (!k3_wire_get(field.octets, 4, 18, 14, &value)) __builtin_trap();
    return value;
}

static inline unsigned sysv_minor(u32 field)
{
    unsigned long value;
    if (!k3_wire_get(field.octets, 4, 0, 18, &value)) __builtin_trap();
    return value;
}
#endif

/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/random.h>
#include <asm/k3_prandom.h>

#ifdef CONFIG_SMP
#error Full PRNG initialization needs per-CPU state on SMP
#endif

void prandom_seed_full_state(struct rnd_state *state)
{
    __u32 seeds[4];
    k3_get_random_octets(seeds, sizeof(seeds));
    k3_prandom_initialize_full(state, seeds);
}

/* sizeof and buffer lengths are native storage-word units in T27 v1.
 * Fill every trit, including the upper trits of integer/pointer objects. */
void get_random_bytes(void *buf, unsigned long len)
{
    unsigned long *out = buf;
    unsigned long i = 0;
    while (i < len) {
        out[i] = get_random_long();
        i++;
    }
}

/* Explicit narrow-character output has canonical 9-trit values. Binary
 * cryptographic octets cross only k3_get_random_octets. */
void k3_get_random_trytes(unsigned char *out, unsigned long len)
{
    unsigned long i = 0;
    while (i < len) {
        unsigned char sample[2], value = 0;
        int status = 0;
        while (!status) {
            k3_get_random_octets(sample, 2);
            status = k3_random_tryte_candidate(sample, &value);
            if (status < 0)
                __builtin_trap();
        }
        out[i] = value;
        i++;
    }
}

unsigned long get_random_long(void)
{
    unsigned char sample[6];
    unsigned long value = 0;
    while (1) {
        k3_get_random_octets(sample, 6);
        int status = k3_random_word_candidate(sample, &value);
        if (status < 0)
            __builtin_trap();
        if (status)
            return value;
    }
    return value;
}

unsigned long k3_get_random_below(unsigned long ceil)
{
    if (!ceil)
        __builtin_trap();
    if (ceil == 1)
        return 0;
    unsigned long value = 0;
    while (!k3_random_below_candidate(get_random_long(), ceil, &value)) {}
    return value;
}

unsigned long k3_get_random_above(unsigned long floor)
{
    if (floor == 7625597484986UL)
        __builtin_trap();
    return floor + 1 + k3_get_random_below(7625597484986UL - floor);
}

unsigned long k3_get_random_inclusive(unsigned long floor, unsigned long ceil)
{
    if (floor > ceil)
        __builtin_trap();
    if (!floor && ceil == 7625597484986UL)
        return get_random_long();
    return floor + k3_get_random_below(ceil - floor + 1);
}

static void binary_octets(unsigned char *out, int cells)
{
    unsigned char data[8];
    k3_get_random_octets(data, cells);
    int i = 0;
    while (i < cells) {
        if (data[i] > 255)
            __builtin_trap();
        i++;
    }
    i = 0;
    while (i < cells) {
        out[i] = data[i];
        i++;
    }
}

void k3_get_random_u8(__u8 *out) { binary_octets(out->octets, 1); }
void k3_get_random_u16(__u16 *out) { binary_octets(out->octets, 2); }
void k3_get_random_u32(__u32 *out) { binary_octets(out->octets, 4); }
void k3_get_random_u64(__u64 *out) { binary_octets(out->octets, 8); }

int get_random_long_wait(unsigned long *out)
{
    int status = wait_for_random_bytes();
    if (status)
        return status;
    *out = get_random_long();
    return 0;
}

int k3_get_random_u32_wait(__u32 *out)
{
    int status = wait_for_random_bytes();
    if (status)
        return status;
    k3_get_random_u32(out);
    return 0;
}

int k3_get_random_u64_wait(__u64 *out)
{
    int status = wait_for_random_bytes();
    if (status)
        return status;
    k3_get_random_u64(out);
    return 0;
}

unsigned long k3_get_random_binary32_value(void)
{
    __u32 wire;
    unsigned long value = 0;
    k3_get_random_u32(&wire);
    if (k3_random_binary32_candidate(wire.octets, &value) != 1)
        __builtin_trap();
    return value;
}

unsigned long k3_get_random_binary32_below(unsigned long ceil)
{
    if (!ceil || ceil > 4294967296UL)
        __builtin_trap();
    if (ceil == 1)
        return 0;
    unsigned long value = 0;
    while (!k3_random_binary32_below_candidate(k3_get_random_binary32_value(),
                                               ceil, &value)) {}
    return value;
}

unsigned long k3_get_random_binary32_above(unsigned long floor)
{
    if (floor >= 4294967295UL)
        __builtin_trap();
    return floor + 1 + k3_get_random_binary32_below(4294967295UL - floor);
}

unsigned long k3_get_random_binary32_inclusive(unsigned long floor,
                                              unsigned long ceil)
{
    if (floor > ceil || ceil > 4294967295UL)
        __builtin_trap();
    return floor + k3_get_random_binary32_below(ceil - floor + 1);
}

void add_latent_entropy(void)
{
    add_device_randomness((const void *)0, 0);
}

int get_random_bytes_wait(void *buf, unsigned long len)
{
    int status = wait_for_random_bytes();
    get_random_bytes(buf, len);
    return status;
}

/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_SEQ_H
#define K3_NATIVE_SEQ_H

#include <linux/seq_file.h>
#include <asm/k3_div54.h>
#include <asm/k3_scale.h>

/* Match seq_putc for a single cell and seq_write for longer delimiters. */
static inline void k3_seq_delimiter(struct seq_file *m, const char *s)
{
    if (!s || !*s || m->count >= m->size)
        return;
    if (!s[1]) {
        m->buf[m->count++] = *s;
        return;
    }
    size_t len = strlen(s);
    if (len >= m->size - m->count) {
        m->count = m->size;
        return;
    }
    memcpy(m->buf + m->count, s, len);
    m->count += len;
}

static inline void k3_seq_decimal(struct seq_file *m, const char *delimiter,
                                  __k3_u54 value, unsigned int width,
                                  bool is_signed, bool negative)
{
    /* Preserve the two distinct minimum-space guards in fs/seq_file.c. */
    if (m->count >= m->size || m->size - m->count <= (is_signed ? 3 : 2)) {
        m->count = m->size;
        return;
    }
    k3_seq_delimiter(m, delimiter);
    if (!width)
        width = 1;
    if (m->size - m->count <= (is_signed ? 2 : width)) {
        m->count = m->size;
        return;
    }
    if (negative)
        m->buf[m->count++] = '-';
    int len = k3_num_to_str54(m->buf + m->count, m->size - m->count, &value, width);
    if (!len)
        m->count = m->size;
    else
        m->count += len;
}

static inline void k3_seq_signed(struct seq_file *m, const char *delimiter,
                                 __k3_s54 value)
{
    __k3_u54 magnitude;
    bool negative = k3_s54_magnitude(&value, &magnitude);
    k3_seq_decimal(m, delimiter, magnitude, 0, true, negative);
}

static inline void k3_seq_hex(struct seq_file *m, const char *delimiter,
                              __k3_u54 value, unsigned int width)
{
    /* 3^54 - 1 has 22 hex digits. Only the printed radix changes. */
    char digits[22];
    unsigned int n = 0;
    k3_seq_delimiter(m, delimiter);
    do {
        unsigned int digit = k3_u54_div_word(&value, 16);
        digits[n++] = digit < 10 ? '0' + digit : 'a' + digit - 10;
    } while (value.low || value.high);
    if (m->count >= m->size || width > m->size - m->count ||
        n > m->size - m->count) {
        m->count = m->size;
        return;
    }
    while (width > n) {
        m->buf[m->count++] = '0';
        width--;
    }
    while (n)
        m->buf[m->count++] = digits[--n];
}
#endif

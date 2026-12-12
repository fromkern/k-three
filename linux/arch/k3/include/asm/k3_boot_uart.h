/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_BOOT_UART_H
#define K3_BOOT_UART_H
#include <asm/io.h>

struct console;

/* Supervisor MMIO at reset is identity-mapped. The UART consumes an
 * octet per store. Never truncate a native character to an unrelated
 * control code, and do not stop at embedded NULs in counted writes.
 */
#define K3_BOOT_UART_DATA ((volatile void *)6000UL)

static inline void k3_boot_write(struct console *con, const char *s, unsigned int count)
{
    (void)con;
    while (count--) {
        unsigned int c = (unsigned char)*s++;
        writeb(c <= 255 ? c : '?', K3_BOOT_UART_DATA);
    }
}

#endif

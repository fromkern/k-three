/* SPDX-License-Identifier: EUPL-1.2 */
#include <asm/k3_boot_uart.h>
int main(void)
{
    char msg[7] = { 'a', 0, 255, 256, -1, 'z', 'x' };
    k3_boot_write((struct console *)0, msg, 6);
    k3_boot_write((struct console *)0, msg, 0);
    return 42;
}

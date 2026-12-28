/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef _UAPI_ASM_K3_CONSOLE_H
#define _UAPI_ASM_K3_CONSOLE_H
/* PID 1 may delegate the single UART to a child process group leader
 * in its own session. Passing 1 revokes the grant. Both set foreground. */
#define K3_TIOCSOWNER 0x4b31
#endif

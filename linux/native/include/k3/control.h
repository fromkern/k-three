/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_CONTROL_H
#define K3_NATIVE_CONTROL_H
#include <k3/types.h>
#define K3_NATIVE_CONTROL_BASE 531441
/* Supervisor reference MMIO v1. Register offsets/commands are protocol values,
 * not balanced-trit bitmap cells. Calls leave staging registers modified.
 * Read rejects invalid register indices with -1. Write returns device status
 * (0 accepted, -1 rejected). Compound helpers stop on each rejected stage;
 * command/map/unmap return 1 on success, 0 on rejection. */
k3_word k3t_read(k3_word index);
k3_word k3t_write(k3_word index, k3_word value);
k3_word k3t_command(k3_word command);
k3_word k3t_map(k3_word asid, k3_addr va, k3_addr pa, k3_word flags);
k3_word k3t_unmap(k3_word asid, k3_addr va);
k3_word k3t_translate(k3_word asid, k3_addr va, k3_word access, k3_addr *out);
#endif

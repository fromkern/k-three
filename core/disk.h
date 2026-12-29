/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_DISK_H
#define K3_DISK_H

#include "io.h"

bool k3_disk_persistent(void);
void k3_disk_reset(void);
bool k3_disk_command(k3_vm *vm, int64_t cmd, int64_t sector, k3_addr addr, int64_t count);
#endif

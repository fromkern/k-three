/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_CONSOLE_H
#define TRINITAS_CONSOLE_H
#include "trruntime.h"
int ksh_console_init(const struct tr_runtime *runtime);
int ksh_console_open(void);
int ksh_console_run(void);
#endif

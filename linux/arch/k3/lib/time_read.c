// SPDX-License-Identifier: GPL-2.0-only
/* Build the upstream seqcount readers separately from the timekeeper writer. */
#define K3_TIME_READ_UNIT
#include "../../../kernel/time/timekeeping.c"

/* SPDX-License-Identifier: EUPL-1.2 */
#include <uapi/linux/ioprio.h>

int k3_ioprio_ops(void);
int k3_ioprio_ops(void)
{
    int hints[5] = { 0, 1, 7, 512, 1023 };
    for (int c = 0; c < 8; ++c)
        for (int level = 0; level < 8; ++level)
            for (int i = 0; i < 5; ++i) {
                unsigned int p = IOPRIO_PRIO_VALUE_HINT(c, level, hints[i]);
                if (IOPRIO_PRIO_CLASS(p) != c || IOPRIO_PRIO_LEVEL(p) != level ||
                    IOPRIO_PRIO_HINT(p) != hints[i] ||
                    IOPRIO_PRIO_DATA(p) != hints[i] * 8 + level)
                    return 1;
            }
    if (IOPRIO_PRIO_VALUE_HINT(7, 7, 1023) != 65535U) return 2;
    if (IOPRIO_PRIO_VALUE_HINT(0, 0, 1024) != 57344U ||
        IOPRIO_PRIO_VALUE(8, 1) != 57344U ||
        IOPRIO_PRIO_VALUE(1, -1) != 57344U) return 3;
    return 0;
}

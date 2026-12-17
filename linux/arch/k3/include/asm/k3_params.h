/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_PARAMS_H
#define K3_PARAMS_H
#include <asm/k3_kstrtox.h>
#include <asm/k3_scale.h>
#include <linux/errno.h>

/* Command line values use native C widths. kstrtou8/u16/s16 write
 * external octet records, which cannot be stored in these objects. */
static inline int k3_param_byte(const char *s, unsigned int base, unsigned char *out)
{
    unsigned int n;
    int ret = kstrtouint(s, base, &n);
    if (ret) return ret;
    if (n > 19682U) return -ERANGE;
    *out = n;
    return 0;
}

static inline int k3_param_ushort(const char *s, unsigned int base, unsigned short *out)
{
    unsigned int n;
    int ret = kstrtouint(s, base, &n);
    if (ret) return ret;
    if (n > 387420488U) return -ERANGE;
    *out = n;
    return 0;
}

static inline int k3_param_short(const char *s, unsigned int base, short *out)
{
    int n;
    int ret = kstrtoint(s, base, &n);
    if (ret) return ret;
    if (n < -193710244 || n > 193710244) return -ERANGE;
    *out = n;
    return 0;
}

/* Kernel parameter getters receive a page. Reserve newline and NUL. */
static inline int k3_param_format54(char *buf, const __k3_u54 *n)
{
    int len = k3_num_to_str54(buf, 26, n, 0);
    if (!len) return -ERANGE;
    buf[len++] = '\n';
    buf[len] = 0;
    return len;
}
#endif

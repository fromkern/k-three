/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/list.h>
#include <linux/dynamic_debug.h>
#include <linux/string.h>

int k3_debug_ops(void);
int k3_debug_ops(void)
{
    struct _ddebug desc[2];
    unsigned long words[4];
    void *ptrs[2];
    __u64 record, records[2];
    __k3_u54 quantity;
    char *end;
    int ints[6];

    desc[0].lineno = 300000;
    desc[0].class_id = _DPRINTK_CLASS_DFLT;
    desc[0].flags = _DPRINTK_FLAGS_PRINT | _DPRINTK_FLAGS_INCL_ANY;
    if (desc[0].class_id != 63 || desc[0].flags != 364) return 1;
    desc[0].flags = _DPRINTK_FLAGS_INCL_LINENO;
    if (desc[0].lineno != 300000 || desc[0].class_id != 63 || desc[0].flags != 27) return 2;
    if (memset_l(words, 7625597484986UL, 4) != words) return 3;
    if (memset_p(ptrs, (void *)3812798742494UL, 2) != ptrs) return 4;
    if ((unsigned long)ptrs[1] != 3812798742494UL) return 5;
    words[0] = 3812798742494UL;
    words[1] = 3812798742493UL;
    if (memmove(words + 1, words, 3) != words + 1) return 6;
    if (words[1] != 3812798742494UL || words[2] != 3812798742493UL || words[3] != 7625597484986UL) return 7;
    memmove(words, words + 1, 3);
    if (words[0] != 3812798742494UL || words[1] != 3812798742493UL || words[2] != 7625597484986UL) return 8;
    if (memcpy(words + 3, words, 1) != words + 3 || words[3] != words[0]) return 9;
    memzero_explicit(words + 1, 2);
    if (words[1] || words[2] || words[3] != 3812798742494UL) return 10;
    for (int i = 0; i < 8; ++i) record.octets[i] = 255 - i;
    if (memset64(records, record, 2) != records) return 11;
    if (records[0].octets[0] != 255 || records[1].octets[7] != 248) return 12;
    quantity = memparse("1E,", &end);
    if (quantity.low != 7420851662446UL || quantity.high != 151190 || *end != ',') return 13;
    quantity = memparse("0x1fk!", &end);
    if (quantity.low != 31744 || quantity.high || *end != '!') return 14;
    end = get_options("-2,3-5,010!", 6, ints);
    if (ints[0] != 5 || ints[1] != -2 || ints[2] != 3 || ints[3] != 4 || ints[4] != 5 || ints[5] != 8 || *end != '!') return 15;
    if (!parse_option_str("a,abc,d", "abc") || parse_option_str("abc,d", "ab")) return 16;
    words[0] = 0;
    words[1] = 19683;
    words[2] = 0;
    if (memchr_inv(words, 0, 3) != words + 1 || memchr_inv(words, 0, 1)) return 17;
    if (memchr(words + 1, 0, 2) != words + 2 || memchr(words + 1, 0, 1)) return 18;
    if (memchr_inv(NULL, 0, 0) || memchr(NULL, 0, 0)) return 19;
    return 0;
}

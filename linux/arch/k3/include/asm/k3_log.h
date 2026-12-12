/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_LOG_H
#define K3_LOG_H
/* CONFIG_LOG_BUF_SHIFT specifies a minimum of 2^n characters. Choose
 * ceil(log_3(2^n)) over the upstream Kconfig range 12..25. */
#define K3_LOG_ORDER(n) ((n)<=12 ? 8 : (n)<=14 ? 9 : (n)==15 ? 10 : \
                         (n)<=17 ? 11 : (n)<=19 ? 12 : (n)==20 ? 13 : \
                         (n)<=22 ? 14 : (n)==23 ? 15 : 16)
#define K3_LOG_AVG_ORDER 3
#define K3_LOG_MAX_REQUEST 2147483648UL
#define K3_LOG_SIZE(order) (1UL << (order))
/* The upper two trits carry four descriptor states. The lower 25
 * trits form a cyclic ID, divisible by every supported descriptor count.
 * Even state 3 with the largest ID fits a positive balanced word. */
#define K3_LOG_ID_RADIX 847288609443UL
#define K3_LOG_ID(v) ((unsigned long)(v) % K3_LOG_ID_RADIX)
#define K3_LOG_STATE(v) ((unsigned long)(v) / K3_LOG_ID_RADIX)
#define K3_LOG_PACK(id,state) ((unsigned long)(state) * K3_LOG_ID_RADIX + (id))
#define K3_LOG_INDEX(pos,size) ((unsigned long)(pos) % (size))
#define K3_LOG_WRAPS(pos,size) ((unsigned long)(pos) / (size))
#define K3_LOG_WRAP_START(pos,size) ((unsigned long)(pos) / (size) * (size))
/* Block positions are multiples of three even across the 3^27 wrap.
 * The other two residues distinguish failure and an empty record. */
#define K3_LOG_DATALESS(pos) ((unsigned long)(pos) % 3UL)
#define K3_LOG_BLOCK_ALIGN 3
unsigned int k3_log_order(unsigned long cells);
unsigned long k3_log_capacity(unsigned long requested);
_Bool k3_log_parse_size(const char *arg, unsigned long *out);
#endif

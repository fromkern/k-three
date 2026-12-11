/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
#ifndef K3_NATIVE_WIRE_BITS_H
#define K3_NATIVE_WIRE_BITS_H
/* External octets stored in native cells, least-significant octet first.
 * Numeric fields are 1..32 binary bits; any() supports 1..64. Invalid spans,
 * octets or values return zero and leave outputs unchanged. Buffers must be
 * stable, backed and valid; this is not a concurrent/seqlock snapshot reader.
 * These operations do not specify binary CPU integers or C bitfield packing. */
int k3_wire_get(const unsigned char *octets,int cells,int first,int width,unsigned long *out);
int k3_wire_put(unsigned char *octets,int cells,int first,int width,unsigned long value);
int k3_wire_any(const unsigned char *octets,int cells,int first,int width,int *out);
#endif

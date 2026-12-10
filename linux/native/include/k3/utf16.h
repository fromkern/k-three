/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_NATIVE_UTF16_H
#define K3_NATIVE_UTF16_H
#include <stddef.h>
/* UTF-16 code units/octets are checked format values in native word storage.
 * They never define the representation of native wchar_t or C byte storage.
 * Decode/encode return consumed/produced units (1 or 2), zero on failure.
 * Failed conversions preserve all output words. */
int k3t_utf16_decode(const unsigned *units, size_t count, wchar_t *out);
int k3t_utf16_encode(wchar_t scalar, unsigned *units, size_t capacity);
int k3t_utf16_load(const unsigned *octets, int big_endian, unsigned *unit);
int k3t_utf16_store(unsigned unit, int big_endian, unsigned *octets);
#endif

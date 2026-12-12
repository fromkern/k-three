/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_TIME_WIRE_H
#define K3_TIME_WIRE_H
#include <asm/k3_time54.h>
/* Explicit signed binary64 timestamp field, least significant octet first.
 * Units are caller-defined and unchanged. Stable buffers required. Invalid
 * octets or out-of-range native timestamps leave the destination unchanged. */
_Bool k3_time_decode_le64(const __s64 *field, time64_t *out);
_Bool k3_time_encode_le64(const time64_t *value, __s64 *field);
#endif

/*
 * K-Three 2-bit-per-trit packed encoding.
 *
 * Each balanced trit (-1, 0, +1) is encoded in 2 bits:
 *   00 (0) ->  0
 *   01 (1) -> +1
 *   10 (2) -> -1
 *   11 (3) -> invalid / reserved
 *
 * A 27-trit word is packed into 54 bits of a uint64_t.  Trit 0 is in bits
 * [1..0], trit 1 in bits [3..2], ..., trit 26 in bits [53..52].
 *
 * The stream format packs four words (216 bits) into exactly 27 bytes.  Any
 * trailing one to three words are written as 7 bytes each (54 bits, two spare
 * high bits).
 */

#ifndef K3_PACKED_H
#define K3_PACKED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ternary.h"

#define K3_PACKED_TRIT_MASK 0x3u
#define K3_PACKED_BITS (K3_TRITS * 2)
#define K3_PACKED_WORD_MASK ((UINT64_C(1) << K3_PACKED_BITS) - 1)

#define K3_PACKED_ZERO 0x00u
#define K3_PACKED_POS  0x01u
#define K3_PACKED_NEG  0x02u
#define K3_PACKED_INV  0x03u

/* Encode a single trit (-1, 0, +1) into 2-bit representation (0..3). */
uint8_t bt_pack_trit(trit_t t);

/* Decode a 2-bit value into a trit. Returns false if bits == 11 (invalid). */
bool bt_unpack_trit(uint8_t bits, trit_t *out);

/* Check if a 54-bit packed word contains only valid trits (no 11 pairs). */
bool bt_packed_word_valid(uint64_t packed);

/* Pack a 27-trit bt_word into a 54-bit integer. Returns false on invalid input. */
bool bt_word_pack(const bt_word *w, uint64_t *out);

/* Unpack a 54-bit integer into a 27-trit bt_word. Returns false on invalid bits. */
bool bt_word_unpack(uint64_t packed, bt_word *out);

/* Fast packed negation: swaps 01 (+1) and 10 (-1). Preserves 00 and 11. */
uint64_t bt_packed_neg(uint64_t packed);

/*
 * Pack an array of bt_words into a compact byte stream.
 * Four words (216 bits) fit exactly into 27 bytes; trailing words use 7 bytes
 * each.  Returns bytes written.
 */
size_t bt_pack_stream(const bt_word *words, size_t count, uint8_t *buf, size_t buf_cap);

/* Unpack a compact byte stream into an array of bt_words. Returns words read. */
size_t bt_unpack_stream(const uint8_t *buf, size_t byte_count, bt_word *words, size_t words_cap);

/* Worst-case byte size of packing `count` words. */
size_t bt_packed_stream_size(size_t count);

#endif /* K3_PACKED_H */

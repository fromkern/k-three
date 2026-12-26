/*
 * Host-side word-image I/O for the K-Three tools.
 *
 * The image format is a debugging convenience, not part of the ISA: signed
 * decimal 27-trit words separated by whitespace or commas.  ';', '#' and '//'
 * start comments.  This module uses stdio and is therefore not part of the VM
 * core.
 */

#ifndef K3_IMAGE_H
#define K3_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "memory.h"

#define K3B_MAGIC "\x7FK3W"
#define K3B_VERSION 3
/* Tool storage, independent of the ISA. Objects and default executables
 * use 13 banks. An explicitly enlarged final image uses up to 27 banks
 * and needs a VM launched with a matching frame budget. */
#define K3_IMAGE_MAX_WORDS 2302911 /* 13 * 3^11, default 64 MiB */
#define K3_LARGE_IMAGE_WORDS 4782969 /* 3^14, 128 MiB */

/* Logical header fields; disk serialization is 40 bytes, little-endian. */
typedef struct k3b_header {
    char magic[4];          /* "\x7FK3W" */
    uint16_t version;       /* 3 */
    uint16_t reserved;      /* 0, keeps the layout padding-free */
    uint64_t entry_point;   /* Initial PC (default 0) */
    uint64_t load_base;     /* Logical word address of payload start */
    uint64_t word_count;    /* Number of 27-trit words */
    uint64_t payload_bytes; /* Byte size of packed stream */
} k3b_header;

/*
 * Read up to `capacity` words from `path` into `words`.
 * Automatically detects whether the file is binary (.k3b) or text (.k3).
 */
bool k3_image_read(const char *path, bt_word *words, size_t capacity,
                   size_t *count);

/* Read an image and return its binary entry point (zero for text images). */
bool k3_image_read_entry(const char *path, bt_word *words, size_t capacity,
                         size_t *count, uint64_t *entry_point);

bool k3_image_read_info(const char *path, bt_word *words, size_t capacity,
                        size_t *count, uint64_t *base, uint64_t *entry);
bool k3_image_write_at(const char *path, const bt_word *words, size_t count,
                       uint64_t base, uint64_t entry, bool binary);

/* Write `count` words, one per line, in decimal text format. */
bool k3_image_write(const char *path, const bt_word *words, size_t count);

/* Write `count` words in compact binary (.k3b) format using 2-bit/trit stream. */
bool k3_image_write_binary(const char *path, const bt_word *words, size_t count, uint64_t entry_point);

/* Check if a file starts with the K3B binary magic header. */
bool k3_image_is_binary(const char *path);

#endif /* K3_IMAGE_H */

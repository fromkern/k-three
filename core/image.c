#include "image.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "packed.h"

/* Version 3 has a fixed 40-byte little-endian header, never a host struct. */
static void put_le(uint8_t *p, uint64_t value, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

static uint64_t get_le(const uint8_t *p, unsigned n)
{
    uint64_t value = 0;
    for (unsigned i = 0; i < n; ++i) value |= (uint64_t)p[i] << (8 * i);
    return value;
}

bool k3_image_is_binary(const char *path)
{
    if (path == NULL) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char magic[4];
    size_t read_bytes = fread(magic, 1, 4, f);
    fclose(f);
    return (read_bytes == 4 && memcmp(magic, K3B_MAGIC, 4) == 0);
}

bool k3_image_write_at(const char *path, const bt_word *words, size_t count,
                       uint64_t base, uint64_t entry, bool binary)
{
    if (!path || (!words && count) || !k3_address_range(base, count) || entry > K3_ADDRESS_MAX) return false;
    size_t payload_bytes = bt_packed_stream_size(count);
    if (count && !payload_bytes) return false;
    for (size_t i = 0; i < count; ++i) if (!bt_valid(words[i].t, K3_TRITS)) return false;
    if (!binary) {
        FILE *f = fopen(path, "w");
        if (!f) return false;
        bool ok = true;
        if (base || entry) ok = fprintf(f, "@k3-v3 %llu %llu\n",
            (unsigned long long)base, (unsigned long long)entry) > 0;
        for (size_t i = 0; ok && i < count; ++i)
            ok = fprintf(f, "%lld\n", (long long)bt_word_value(&words[i])) > 0;
        if (fclose(f) != 0) ok = false;
        return ok;
    }
    uint8_t *payload = count ? malloc(payload_bytes) : NULL;
    if (count && (!payload || bt_pack_stream(words, count, payload, payload_bytes) != payload_bytes)) {
        free(payload); return false;
    }
    FILE *f = fopen(path, "wb");
    if (!f) { free(payload); return false; }
    uint8_t header[40] = {0};
    memcpy(header, K3B_MAGIC, 4);
    put_le(header + 4, K3B_VERSION, 2);
    put_le(header + 8, entry, 8);
    put_le(header + 16, base, 8);
    put_le(header + 24, count, 8);
    put_le(header + 32, payload_bytes, 8);
    bool ok = fwrite(header, 1, sizeof(header), f) == sizeof(header);
    if (ok && payload_bytes) ok = fwrite(payload, 1, payload_bytes, f) == payload_bytes;
    free(payload);
    if (fclose(f) != 0) ok = false;
    return ok;
}

bool k3_image_write_binary(const char *path, const bt_word *words, size_t count, uint64_t entry)
{ return k3_image_write_at(path, words, count, 0, entry, true); }

bool k3_image_read_info(const char *path, bt_word *words, size_t capacity,
                        size_t *count, uint64_t *load_base, uint64_t *entry_point)
{
    FILE *f;
    char line[512];
    size_t n = 0;

    if (count == NULL || (words == NULL && capacity != 0)) {
        return false;
    }
    *count = 0;
    if (entry_point != NULL) *entry_point = 0;
    if (load_base != NULL) *load_base = 0;
    uint64_t base = 0, entry = 0;
    bool metadata = false;
    if (path == NULL) return false;

    f = fopen(path, "rb");
    if (f == NULL) {
        perror(path);
        return false;
    }

    /* Check for .k3b binary format */
    char magic[4];
    if (fread(magic, 1, 4, f) == 4 && memcmp(magic, K3B_MAGIC, 4) == 0) {
        uint8_t header[40] = {0};
        memcpy(header, magic, 4);
        if (fread(header + 4, 1, 4, f) != 4) { fclose(f); return false; }
        uint64_t version = get_le(header + 4, 2);
        size_t header_size = version == 2 ? 20 : 40;
        if ((version != 2 && version != K3B_VERSION) || get_le(header + 6, 2) ||
            fread(header + 8, 1, header_size - 8, f) != header_size - 8) {
            fclose(f); return false;
        }
        uint64_t word_count = get_le(header + (version == 2 ? 12 : 24), version == 2 ? 4 : 8);
        uint64_t payload_bytes = get_le(header + (version == 2 ? 16 : 32), version == 2 ? 4 : 8);
        entry = get_le(header + 8, version == 2 ? 4 : 8);
        base = version == 2 ? 0 : get_le(header + 16, 8);
        if (word_count > capacity || payload_bytes > SIZE_MAX ||
            !k3_address_range(base, word_count) || entry > K3_ADDRESS_MAX ||
            bt_packed_stream_size((size_t)word_count) != payload_bytes ||
            (word_count && !payload_bytes)) {
            fprintf(stderr, "%s: invalid binary header or capacity\n", path);
            fclose(f); return false;
        }
        if (payload_bytes != 0) {
            uint8_t *payload = malloc(payload_bytes);
            if (payload == NULL) {
                fclose(f);
                return false;
            }
            bool ok = fread(payload, 1, payload_bytes, f) == payload_bytes &&
                bt_unpack_stream(payload, payload_bytes, words, word_count) == word_count;
            free(payload);
            if (!ok) {
                fprintf(stderr, "%s: invalid or truncated binary payload\n", path);
                fclose(f);
                return false;
            }
        }
        bool ok = fgetc(f) == EOF && !ferror(f);
        fclose(f);
        if (!ok) return false;
        if (entry_point != NULL) *entry_point = entry;
        if (load_base != NULL) *load_base = base;
        *count = word_count;
        return true;
    }

    /* Not binary: rewind and read as text .k3 image */
    rewind(f);

    while (fgets(line, sizeof(line), f) != NULL) {
        size_t len = strlen(line);
        char *p = line;
        char *tok;

        if (len == sizeof(line) - 1 && line[len - 1] != '\n' && !feof(f)) {
            fprintf(stderr, "%s: line too long\n", path);
            fclose(f);
            return false;
        }

        while (*p == ' ' || *p == '\t') {
            ++p;
        }
        if (strncmp(p, "@k3-v3 ", 7) == 0) {
            char *end;
            if (n || metadata) { fclose(f); return false; }
            p += 7;
            if (*p == '-') { fclose(f); return false; }
            errno = 0; base = strtoull(p, &end, 10);
            if (errno || end == p || (*end != ' ' && *end != '\t')) { fclose(f); return false; }
            p = end;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p == '-') { fclose(f); return false; }
            errno = 0; entry = strtoull(p, &end, 10);
            if (errno || end == p) { fclose(f); return false; }
            while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') ++end;
            if (*end || base > K3_ADDRESS_MAX || entry > K3_ADDRESS_MAX) { fclose(f); return false; }
            metadata = true; continue;
        }
        if (*p == '\0' || *p == '#' || *p == ';') {
            continue;
        }
        for (size_t i = 0; p[i] != '\0'; ++i) {
            if (p[i] == ';' || p[i] == '#' ||
                (p[i] == '/' && p[i + 1] == '/')) {
                p[i] = '\0';
                break;
            }
        }

        tok = strtok(p, " \t\r\n,");
        while (tok != NULL) {
            char *end = NULL;
            errno = 0;
            long long value = strtoll(tok, &end, 10);
            bt_word word;

            if (errno == ERANGE || end == tok || *end != '\0') {
                fprintf(stderr, "%s: invalid word '%s'\n", path, tok);
                fclose(f);
                return false;
            }
            if (!bt_word_from_i64((int64_t)value, &word)) {
                fprintf(stderr, "%s: %lld does not fit in 27 trits\n",
                        path, value);
                fclose(f);
                return false;
            }
            if (n >= capacity) {
                fprintf(stderr, "%s: more than %zu words\n", path, capacity);
                fclose(f);
                return false;
            }
            words[n++] = word;
            tok = strtok(NULL, " \t\r\n,");
        }
    }

    if (ferror(f)) {
        fprintf(stderr, "%s: read error\n", path);
        fclose(f);
        return false;
    }
    fclose(f);

    if (!k3_address_range(base, n)) return false;
    if (load_base) *load_base = base;
    if (entry_point) *entry_point = entry;
    *count = n;
    return true;
}

bool k3_image_write(const char *path, const bt_word *words, size_t count)
{ return k3_image_write_at(path, words, count, 0, 0, false); }

bool k3_image_read(const char *path, bt_word *words, size_t capacity, size_t *count)
{ return k3_image_read_info(path, words, capacity, count, NULL, NULL); }

bool k3_image_read_entry(const char *path, bt_word *words, size_t capacity,
                         size_t *count, uint64_t *entry)
{ return k3_image_read_info(path, words, capacity, count, NULL, entry); }

/*
 * Text and compact binary (.k3b) image round-trip tests for image.c.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "image.h"
#include "packed.h"
#include "ternary.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(expr) do { \
    g_checks++; \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
        g_failures++; \
    } \
} while (0)

static const char *TEXT_PATH = "/tmp/k3_test_image.k3";
static const char *BIN_PATH = "/tmp/k3_test_image.k3b";
static const char *BAD_PATH = "/tmp/k3_test_image_bad.k3";
static const char *EMPTY_PATH = "/tmp/k3_test_image_empty.k3";
static const char *TRUNC_PATH = "/tmp/k3_test_image_trunc.k3b";

static void words_to_i64(const bt_word *words, size_t count, int64_t *out)
{
    for (size_t i = 0; i < count; ++i) {
        out[i] = 0;
        (void)bt_word_to_i64(&words[i], &out[i]);
    }
}

static void test_text_roundtrip(void)
{
    const int64_t values[] = {
        0, 1, -1, 9841, -9841, 1234, -5678,
        K3_WORD_MAX, K3_WORD_MIN, INT64_C(1234567890123)
    };
    const size_t count = sizeof(values) / sizeof(values[0]);
    bt_word words[16];
    bt_word loaded[16];
    size_t read = 0;
    int64_t got[16];

    for (size_t i = 0; i < count; ++i) {
        CHECK(bt_word_from_i64(values[i], &words[i]));
    }

    CHECK(k3_image_write(TEXT_PATH, words, count));
    CHECK(!k3_image_is_binary(TEXT_PATH));
    CHECK(k3_image_read(TEXT_PATH, loaded, 16, &read));
    CHECK(read == count);
    words_to_i64(loaded, read, got);
    for (size_t i = 0; i < count; ++i) {
        CHECK(got[i] == values[i]);
    }
}

static void test_binary_roundtrip(void)
{
    const int64_t values[] = {
        2, 3, 5, 7, 11, 13, 17, 19, 23,
        K3_WORD_MAX, K3_WORD_MIN, -1
    };
    const size_t count = sizeof(values) / sizeof(values[0]);
    bt_word words[16];
    bt_word loaded[16];
    size_t read = 0;
    int64_t got[16];

    for (size_t i = 0; i < count; ++i) {
        CHECK(bt_word_from_i64(values[i], &words[i]));
    }

    CHECK(k3_image_write_binary(BIN_PATH, words, count, 1234));
    CHECK(k3_image_is_binary(BIN_PATH));
    CHECK(k3_image_read(BIN_PATH, loaded, 16, &read));
    CHECK(read == count);
    words_to_i64(loaded, read, got);
    for (size_t i = 0; i < count; ++i) {
        CHECK(got[i] == values[i]);
    }

    /* Verify the on-disk header and payload length. */
    {
        FILE *f = fopen(BIN_PATH, "rb");
        CHECK(f != NULL);
        if (f != NULL) {
            k3b_header header;
            long size;
            CHECK(fread(&header, sizeof header, 1, f) == 1);
            CHECK(memcmp(header.magic, "\x7FK3W", 4) == 0);
            CHECK(header.version == 3);
            CHECK(header.load_base == 0);
            CHECK(header.reserved == 0);
            CHECK(header.entry_point == 1234);
            CHECK(header.word_count == count);
            CHECK(header.payload_bytes == bt_packed_stream_size(count));
            CHECK(fseek(f, 0, SEEK_END) == 0);
            size = ftell(f);
            CHECK(size == (long)(sizeof header + header.payload_bytes));
            fclose(f);
        }
    }

    /* A capacity smaller than the stored word count is rejected. */
    read = 99;
    CHECK(!k3_image_read(BIN_PATH, loaded, 3, &read));
    CHECK(read == 0);
}

static void test_empty_and_errors(void)
{
    bt_word loaded[4];
    size_t read = 123;

    /* Empty text image: successful read with zero words. */
    CHECK(k3_image_write(EMPTY_PATH, NULL, 0));
    CHECK(k3_image_read(EMPTY_PATH, loaded, 4, &read));
    CHECK(read == 0);

    /* Missing file: failure, count cleared. */
    read = 123;
    CHECK(!k3_image_read("/tmp/k3_test_image_missing.k3", loaded, 4, &read));
    CHECK(read == 0);

    /* Invalid decimal word. */
    {
        FILE *f = fopen(BAD_PATH, "w");
        CHECK(f != NULL);
        if (f != NULL) {
            fputs("12 nope 34\n", f);
            fclose(f);
        }
    }
    read = 123;
    CHECK(!k3_image_read(BAD_PATH, loaded, 4, &read));
    CHECK(read == 0);

    /* Out-of-range word. */
    {
        FILE *f = fopen(BAD_PATH, "w");
        CHECK(f != NULL);
        if (f != NULL) {
            fputs("3812798742494\n", f);
            fclose(f);
        }
    }
    CHECK(!k3_image_read(BAD_PATH, loaded, 4, &read));

    /* Truncated binary header. */
    {
        FILE *f = fopen(TRUNC_PATH, "wb");
        CHECK(f != NULL);
        if (f != NULL) {
            fwrite(K3B_MAGIC, 1, 4, f);
            fclose(f);
        }
    }
    CHECK(k3_image_is_binary(TRUNC_PATH));
    read = 123;
    CHECK(!k3_image_read(TRUNC_PATH, loaded, 4, &read));
    CHECK(read == 0);

    /* Binary image with no payload. */
    CHECK(k3_image_write_binary(BIN_PATH, NULL, 0, 0));
    CHECK(k3_image_is_binary(BIN_PATH));
    CHECK(k3_image_read(BIN_PATH, loaded, 4, &read));
    CHECK(read == 0);
}

static void test_comment_parsing(void)
{
    const char *path = "/tmp/k3_test_image_comments.k3";
    bt_word loaded[8];
    size_t read = 0;
    int64_t got[8];
    FILE *f = fopen(path, "w");

    CHECK(f != NULL);
    if (f != NULL) {
        fputs("; comment line\n", f);
        fputs("7, 8  9\n", f);
        fputs("10 // trailing comment\n", f);
        fclose(f);
    }
    CHECK(k3_image_read(path, loaded, 8, &read));
    CHECK(read == 4);
    words_to_i64(loaded, read, got);
    CHECK(got[0] == 7 && got[1] == 8 && got[2] == 9 && got[3] == 10);
    remove(path);
}

static void test_corrupt_binary(void)
{
    bt_word words[4];
    bt_word zero;
    bt_word_zero(&zero);
    size_t count = 0;
    uint64_t entry = 0;
    CHECK(k3_image_write_binary(BIN_PATH, &zero, 1, 7));
    CHECK(k3_image_read_entry(BIN_PATH, words, 4, &count, &entry));
    CHECK(count == 1 && entry == 7);
    /* Mutate one field or payload byte at a time in a fresh valid image. */
    const long offsets[] = {4, 6, 32, 40, 46};
    const int values[] = {1, 1, 0, 3, 64};
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        CHECK(k3_image_write_binary(BIN_PATH, &zero, 1, 0));
        FILE *f = fopen(BIN_PATH, "r+b");
        CHECK(f != NULL);
        if (f == NULL) continue;
        CHECK(fseek(f, offsets[i], SEEK_SET) == 0);
        CHECK(fputc(values[i], f) != EOF);
        fclose(f);
        count = 99;
        CHECK(!k3_image_read(BIN_PATH, words, 4, &count));
        CHECK(count == 0);
    }
    CHECK(k3_image_write_binary(BIN_PATH, &zero, 1, 0));
    FILE *f = fopen(BIN_PATH, "ab");
    CHECK(f != NULL);
    if (f != NULL) { fputc(0, f); fclose(f); }
    CHECK(!k3_image_read(BIN_PATH, words, 4, &count));
    zero.t[0] = 2;
    CHECK(!k3_image_write_binary(BIN_PATH, &zero, 1, 0));
    CHECK(!k3_image_write(TEXT_PATH, &zero, 1));
    CHECK(!k3_image_write_binary(BIN_PATH, words, SIZE_MAX, 0));
    CHECK(!k3_image_read(NULL, words, 4, &count));
}

int main(void)
{
    test_corrupt_binary();
    test_text_roundtrip();
    test_binary_roundtrip();
    test_empty_and_errors();
    test_comment_parsing();

    remove(TEXT_PATH);
    remove(BIN_PATH);
    remove(BAD_PATH);
    remove(EMPTY_PATH);
    remove(TRUNC_PATH);

    printf("test_image: %d checks, %d failures\n", g_checks, g_failures);
    return (g_failures == 0) ? 0 : 1;
}

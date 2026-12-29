#include "ternary.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;
static unsigned long failures;

static void report_failure(const char *file, int line, const char *message)
{
    ++failures;
    if (failures <= 25) {
        fprintf(stderr, "FAIL %s:%d: %s\n", file, line, message);
    }
}

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++checks;                                                            \
        if (!(cond)) {                                                       \
            report_failure(__FILE__, __LINE__, #cond);                       \
        }                                                                    \
    } while (0)

#define CHECK_EQ_I64(got, want)                                              \
    do {                                                                     \
        int64_t got_ = (int64_t)(got);                                        \
        int64_t want_ = (int64_t)(want);                                      \
        ++checks;                                                            \
        if (got_ != want_) {                                                  \
            ++failures;                                                      \
            if (failures <= 25) {                                            \
                fprintf(stderr,                                              \
                        "FAIL %s:%d: %s == %" PRId64 ", want %" PRId64 "\n", \
                        __FILE__, __LINE__, #got, got_, want_);              \
            }                                                                \
        }                                                                    \
    } while (0)

static int64_t pow3i(size_t n)
{
    int64_t p = 1;
    for (size_t i = 0; i < n; ++i) {
        p *= 3;
    }
    return p;
}

/*
 * Independent reference: extract n balanced trits and return the low-n value.
 * Also used to derive the expected carry/high half.
 */
static int64_t reference_wrap(int64_t value, size_t n)
{
    int64_t v = value;
    int64_t low = 0;
    int64_t p = 1;

    for (size_t i = 0; i < n; ++i) {
        int64_t q = v / 3;
        int r = (int)(v - q * 3);

        if (r == 2) {
            r = -1;
            q += 1;
        } else if (r == -2) {
            r = 1;
            q -= 1;
        }

        low += (int64_t)r * p;
        v = q;
        p *= 3;
    }

    return low;
}

/* Independent reference for dropping the low `amount` balanced trits. */
static int64_t reference_shr(int64_t value, size_t amount)
{
    int64_t v = value;

    for (size_t i = 0; i < amount; ++i) {
        int64_t q = v / 3;
        int r = (int)(v - q * 3);

        if (r == 2) {
            q += 1;
        } else if (r == -2) {
            q -= 1;
        }
        v = q;
    }

    return v;
}

static void check_value(const trit_t *t, size_t n, int64_t want,
                        const char *label)
{
    int64_t got = 0;
    bool ok = bt_to_i64(t, n, &got);

    ++checks;
    if (!ok || got != want) {
        ++failures;
        if (failures <= 25) {
            fprintf(stderr,
                    "FAIL %s: value %" PRId64 " (conversion ok=%d), "
                    "want %" PRId64 "\n",
                    label, got, (int)ok, want);
        }
    }

    ++checks;
    if (!bt_valid(t, n)) {
        ++failures;
        if (failures <= 25) {
            fprintf(stderr, "FAIL %s: invalid trit in result\n", label);
        }
    }
}

/* Addition, subtraction, comparison and negation are safe for the full
 * 27-trit range because |a|+|b| <= 2*K3_WORD_MAX fits in int64_t. */
static void verify_add_sub_neg(size_t n, int64_t radix,
                               const trit_t *a, int64_t av,
                               const trit_t *b, int64_t bv)
{
    trit_t out[K3_TRITS];
    trit_t carry = 42;

    int64_t exact = av + bv;
    int64_t wrapped = reference_wrap(exact, n);
    int64_t carry_want = (exact - wrapped) / radix;
    bt_status status = bt_add(a, b, n, out, &carry);

    CHECK((status == BT_OVERFLOW) == (carry_want != 0));
    CHECK_EQ_I64(carry, carry_want);
    check_value(out, n, wrapped, "add");

    CHECK_EQ_I64(bt_add(a, b, n, out, NULL), status);

    exact = av - bv;
    wrapped = reference_wrap(exact, n);
    carry_want = (exact - wrapped) / radix;
    carry = 42;
    status = bt_sub(a, b, n, out, &carry);

    CHECK((status == BT_OVERFLOW) == (carry_want != 0));
    CHECK_EQ_I64(carry, carry_want);
    check_value(out, n, wrapped, "sub");

    CHECK_EQ_I64(bt_sub(a, b, n, out, NULL), status);

    int cmp_want = (av < bv) ? -1 : (av > bv) ? 1 : 0;
    CHECK_EQ_I64(bt_cmp(a, b, n), cmp_want);

    bt_neg(a, n, out);
    check_value(out, n, -av, "neg");
}

/* Multiplication is only checked when |av*bv| is known to fit in int64_t. */
static void verify_mul(size_t n, int64_t radix,
                       const trit_t *a, int64_t av,
                       const trit_t *b, int64_t bv)
{
    trit_t out[K3_TRITS];
    trit_t high[K3_TRITS];

    int64_t exact = av * bv;
    int64_t wrapped = reference_wrap(exact, n);
    int64_t high_want = (exact - wrapped) / radix;
    bt_status status = bt_mul(a, b, n, out, high);

    CHECK((status == BT_OVERFLOW) == (high_want != 0));
    check_value(out, n, wrapped, "mul low");
    check_value(high, n, high_want, "mul high");
}

static void verify_shift(size_t n, const trit_t *a, int64_t av, size_t amount)
{
    trit_t out[K3_TRITS];
    trit_t expect[K3_TRITS];
    bool overflow = false;
    int64_t want = 0;

    bt_zero(expect, n);
    for (size_t i = 0; i < n; ++i) {
        if (i + amount < n) {
            expect[i + amount] = a[i];
        } else if (a[i] != 0) {
            overflow = true;
        }
    }
    CHECK((bt_shl(a, n, amount, out) == BT_OVERFLOW) == overflow);
    CHECK(bt_to_i64(expect, n, &want));
    check_value(out, n, want, "shl");

    bt_zero(expect, n);
    for (size_t i = 0; i < n; ++i) {
        if (i + amount < n) {
            expect[i] = a[i + amount];
        }
    }
    bt_shr(a, n, amount, out);
    CHECK(bt_to_i64(expect, n, &want));
    CHECK_EQ_I64(want, reference_shr(av, amount));
    check_value(out, n, want, "shr");
}

static void test_conversion_4(void)
{
    trit_t t[4];

    for (int v = -40; v <= 40; ++v) {
        CHECK(bt_from_i64(v, t, 4));
        check_value(t, 4, v, "from_i64/4");

        int64_t back = 123;
        CHECK(bt_to_i64(t, 4, &back));
        CHECK_EQ_I64(back, v);
        CHECK_EQ_I64(bt_cmp(t, t, 4), 0);
    }

    CHECK(!bt_from_i64(41, t, 4));
    for (size_t i = 0; i < 4; ++i) {
        CHECK_EQ_I64(t[i], 0);
    }

    CHECK(!bt_from_i64(-41, t, 4));
    for (size_t i = 0; i < 4; ++i) {
        CHECK_EQ_I64(t[i], 0);
    }

    for (size_t i = 0; i < 4; ++i) {
        t[i] = 1;
    }
    check_value(t, 4, 40, "all +1/4");

    for (size_t i = 0; i < 4; ++i) {
        t[i] = -1;
    }
    check_value(t, 4, -40, "all -1/4");
}

static void test_conversion_27(void)
{
    trit_t t[K3_TRITS];
    trit_t all_plus[K3_TRITS];
    trit_t all_minus[K3_TRITS];

    const int64_t boundary[] = {
        0, 1, -1, 2, -2, 3, -3,
        13, -13, 14, -14,
        40, -40, 41, -41,
        9840, -9840, 9841, -9841, 9842, -9842,
        pow3i(13) - 1, -(pow3i(13) - 1),
        pow3i(26), -pow3i(26),
        K3_WORD_MAX - 1, K3_WORD_MIN + 1,
        K3_WORD_MAX, K3_WORD_MIN
    };

    for (size_t i = 0; i < sizeof boundary / sizeof boundary[0]; ++i) {
        CHECK(bt_from_i64(boundary[i], t, K3_TRITS));
        check_value(t, K3_TRITS, boundary[i], "from_i64/27");

        int64_t back = 0;
        CHECK(bt_to_i64(t, K3_TRITS, &back));
        CHECK_EQ_I64(back, boundary[i]);
        CHECK_EQ_I64(bt_cmp(t, t, K3_TRITS), 0);
    }

    CHECK(!bt_from_i64(K3_WORD_MAX + 1, t, K3_TRITS));
    for (size_t i = 0; i < K3_TRITS; ++i) {
        CHECK_EQ_I64(t[i], 0);
    }

    CHECK(!bt_from_i64(K3_WORD_MIN - 1, t, K3_TRITS));
    for (size_t i = 0; i < K3_TRITS; ++i) {
        CHECK_EQ_I64(t[i], 0);
    }

    for (size_t i = 0; i < K3_TRITS; ++i) {
        all_plus[i] = 1;
        all_minus[i] = -1;
    }
    check_value(all_plus, K3_TRITS, K3_WORD_MAX, "all +1/27");
    check_value(all_minus, K3_TRITS, K3_WORD_MIN, "all -1/27");

    bt_word w;
    bt_word_zero(&w);
    CHECK_EQ_I64(bt_word_value(&w), 0);

    CHECK(bt_word_from_i64(K3_WORD_MAX, &w));
    CHECK_EQ_I64(bt_word_value(&w), K3_WORD_MAX);
    CHECK_EQ_I64(bt_word_tryte_value(&w, 0), K3_TRYTE_MAX);
    CHECK_EQ_I64(bt_word_tryte_value(&w, 1), K3_TRYTE_MAX);
    CHECK_EQ_I64(bt_word_tryte_value(&w, 2), K3_TRYTE_MAX);

    CHECK(bt_word_from_i64(K3_WORD_MIN, &w));
    CHECK_EQ_I64(bt_word_value(&w), K3_WORD_MIN);

    CHECK(!bt_word_from_i64(K3_WORD_MAX + 1, &w));
    CHECK_EQ_I64(bt_word_value(&w), 0);

    bt_word_set_value(&w, -1234567);
    CHECK_EQ_I64(bt_word_value(&w), -1234567);
    CHECK_EQ_I64(bt_word_tryte_value(&w, 0), reference_wrap(-1234567, 9));
}

static void test_trytes(void)
{
    trit_t t[K3_TRYTE_TRITS];
    bt_word w;

    CHECK(bt_tryte_value_valid(K3_TRYTE_MIN));
    CHECK(bt_tryte_value_valid(K3_TRYTE_MAX));
    CHECK(!bt_tryte_value_valid(K3_TRYTE_MAX + 1));
    CHECK(!bt_tryte_value_valid(K3_TRYTE_MIN - 1));

    CHECK(bt_tryte_from_i64(K3_TRYTE_MIN, t));
    CHECK(bt_tryte_from_i64(K3_TRYTE_MAX, t));
    CHECK(bt_tryte_valid(t));

    for (unsigned slot = 0; slot < K3_TRYTES_PER_WORD; ++slot) {
        int64_t value = (slot == 0) ? K3_TRYTE_MIN
                                    : ((slot == 1) ? 0 : K3_TRYTE_MAX);
        CHECK(bt_tryte_from_i64(value, t));
        bt_word_zero(&w);
        CHECK(bt_word_set_tryte(&w, slot, t));
        CHECK(bt_word_get_tryte(&w, slot, t));
        CHECK_EQ_I64(bt_word_tryte_value(&w, slot), value);
    }

    bt_word_zero(&w);
    CHECK(!bt_word_get_tryte(&w, 3, t));
    CHECK(!bt_word_set_tryte_value(&w, 3, 0));
    CHECK(!bt_word_set_tryte_value(&w, 0, K3_TRYTE_MAX + 1));

    CHECK(bt_word_set_tryte_value(&w, 0, 1));
    CHECK(bt_word_set_tryte_value(&w, 1, 1));
    CHECK(bt_word_set_tryte_value(&w, 2, 1));
    CHECK_EQ_I64(bt_word_value(&w),
                 1 + INT64_C(19683) + INT64_C(387420489));

    CHECK(bt_word_set_tryte_value(&w, 2, 0));
    CHECK_EQ_I64(bt_word_value(&w), 1 + INT64_C(19683));
}

static void test_ranges(void)
{
    trit_t buf[64];
    int64_t back = 123;

    CHECK(bt_from_i64(0, NULL, 0));
    CHECK(!bt_from_i64(1, NULL, 0));
    CHECK(!bt_from_i64(-1, NULL, 0));

    CHECK(bt_to_i64(NULL, 0, &back));
    CHECK_EQ_I64(back, 0);

    CHECK(bt_from_i64(INT64_MAX, buf, 64));
    CHECK(bt_to_i64(buf, 64, &back));
    CHECK_EQ_I64(back, INT64_MAX);

    CHECK(bt_from_i64(INT64_MIN, buf, 64));
    CHECK(bt_to_i64(buf, 64, &back));
    CHECK_EQ_I64(back, INT64_MIN);

    for (size_t i = 0; i < 40; ++i) {
        buf[i] = 1;
    }
    CHECK(bt_to_i64(buf, 40, &back));
    CHECK_EQ_I64(back, INT64_C(6078832729528464400));

    buf[40] = 1;
    back = 123;
    CHECK(!bt_to_i64(buf, 41, &back));
    CHECK_EQ_I64(back, 0);

    for (size_t i = 0; i < 40; ++i) {
        buf[i] = -1;
    }
    CHECK(bt_to_i64(buf, 40, &back));
    CHECK_EQ_I64(back, INT64_C(-6078832729528464400));

    buf[40] = -1;
    back = 123;
    CHECK(!bt_to_i64(buf, 41, &back));
    CHECK_EQ_I64(back, 0);

    {
        static const int64_t wide_values[] = {
            INT64_MIN, INT64_MIN + 1, INT64_MIN + 2, INT64_MIN + 3,
            INT64_C(-9223372036854775800), INT64_C(-1234567890123456789),
            INT64_C(1234567890123456789), INT64_MAX - 3, INT64_MAX - 2,
            INT64_MAX - 1, INT64_MAX
        };

        for (size_t i = 0;
             i < sizeof wide_values / sizeof wide_values[0]; ++i) {
            CHECK(bt_from_i64(wide_values[i], buf, 64));
            CHECK(bt_to_i64(buf, 64, &back));
            CHECK_EQ_I64(back, wide_values[i]);
        }
    }

    for (size_t i = 0; i < 64; ++i) {
        buf[i] = 1;
    }
    back = 123;
    CHECK(!bt_to_i64(buf, 64, &back));
    CHECK_EQ_I64(back, 0);

    for (size_t i = 0; i < 64; ++i) {
        buf[i] = -1;
    }
    back = 123;
    CHECK(!bt_to_i64(buf, 64, &back));
    CHECK_EQ_I64(back, 0);

    buf[0] = 2;
    back = 123;
    CHECK(!bt_to_i64(buf, 1, &back));
    CHECK_EQ_I64(back, 0);
    CHECK(!bt_valid(buf, 1));

    buf[0] = 1;
    CHECK(bt_valid(buf, 1));

    trit_t z = 0;
    trit_t carry = 7;
    CHECK_EQ_I64(bt_add(&z, &z, 0, &z, &carry), BT_OK);
    CHECK_EQ_I64(carry, 0);
    CHECK_EQ_I64(bt_sub(&z, &z, 0, &z, &carry), BT_OK);
    CHECK_EQ_I64(carry, 0);
    CHECK_EQ_I64(bt_mul(&z, &z, 0, &z, &z), BT_OK);

    trit_t one[4] = {1, 0, 0, 0};
    trit_t out[4];
    CHECK_EQ_I64(bt_shl(one, 4, SIZE_MAX, out), BT_OVERFLOW);
    for (size_t i = 0; i < 4; ++i) {
        CHECK_EQ_I64(out[i], 0);
    }

    bt_shr(one, 4, SIZE_MAX, out);
    for (size_t i = 0; i < 4; ++i) {
        CHECK_EQ_I64(out[i], 0);
    }

    trit_t zero4[4] = {0, 0, 0, 0};
    CHECK_EQ_I64(bt_shl(zero4, 4, 100, out), BT_OK);
    for (size_t i = 0; i < 4; ++i) {
        CHECK_EQ_I64(out[i], 0);
    }
}

static void test_exhaustive_4(void)
{
    enum { VALUE_COUNT = 81, N = 4 };
    trit_t words[VALUE_COUNT][N];

    for (int i = 0; i < VALUE_COUNT; ++i) {
        CHECK(bt_from_i64(i - 40, words[i], N));
    }

    for (int ai = 0; ai < VALUE_COUNT; ++ai) {
        for (int bi = 0; bi < VALUE_COUNT; ++bi) {
            verify_add_sub_neg(N, 81, words[ai], ai - 40, words[bi], bi - 40);
            verify_mul(N, 81, words[ai], ai - 40, words[bi], bi - 40);
        }
    }

    for (int ai = 0; ai < VALUE_COUNT; ++ai) {
        for (size_t amount = 0; amount <= 5; ++amount) {
            verify_shift(N, words[ai], ai - 40, amount);
        }
    }

    /* Documented aliasing support. */
    trit_t a[N];
    trit_t b[N];
    trit_t carry = 0;
    CHECK(bt_from_i64(17, a, N));
    CHECK(bt_from_i64(-5, b, N));

    CHECK_EQ_I64(bt_add(a, b, N, a, &carry), BT_OK);
    CHECK_EQ_I64(carry, 0);
    check_value(a, N, 12, "aliased add");

    CHECK_EQ_I64(bt_sub(a, b, N, a, &carry), BT_OK);
    CHECK_EQ_I64(carry, 0);
    check_value(a, N, 17, "aliased sub");

    bt_neg(a, N, a);
    check_value(a, N, -17, "aliased neg");
}

/* Values whose pairwise products still fit in int64_t, plus the full 27-trit
 * boundaries for the overflow-free operations. */
static const int64_t edge_values[] = {
    0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5,
    13, -13, 14, -14, 40, -40, 41, -41,
    80, -80, 81, -81, 121, -121, 122, -122,
    242, -242, 243, -243,
    1093, -1093, 1094, -1094,
    3280, -3280, 3281, -3281,
    6560, -6560, 6561, -6561,
    9840, -9840, 9841, -9841, 9842, -9842,
    100000, -100000, 1000000, -1000000
};

static void test_edges_27(void)
{
    enum { N = K3_TRITS };
    const int64_t radix = pow3i(N);
    const size_t count = sizeof edge_values / sizeof edge_values[0];
    trit_t words[sizeof edge_values / sizeof edge_values[0]][N];

    for (size_t i = 0; i < count; ++i) {
        CHECK(bt_from_i64(edge_values[i], words[i], N));
        check_value(words[i], N, edge_values[i], "edge conversion");
    }

    for (size_t i = 0; i < count; ++i) {
        for (size_t j = 0; j < count; ++j) {
            verify_add_sub_neg(N, radix, words[i], edge_values[i],
                               words[j], edge_values[j]);
            verify_mul(N, radix, words[i], edge_values[i],
                       words[j], edge_values[j]);
        }
    }

    for (size_t i = 0; i < count; ++i) {
        for (size_t amount = 0; amount <= 10; ++amount) {
            verify_shift(N, words[i], edge_values[i], amount);
        }
    }
}

static void test_boundaries_27(void)
{
    enum { N = K3_TRITS };
    const int64_t radix = pow3i(N);
    trit_t max[N];
    trit_t min[N];
    trit_t one[N];
    trit_t out[N];
    trit_t carry = 42;

    CHECK(bt_from_i64(K3_WORD_MAX, max, N));
    CHECK(bt_from_i64(K3_WORD_MIN, min, N));
    CHECK(bt_from_i64(1, one, N));

    /* MAX + 1 wraps to MIN and reports a +1 carry. */
    CHECK_EQ_I64(bt_add(max, one, N, out, &carry), BT_OVERFLOW);
    CHECK_EQ_I64(carry, 1);
    check_value(out, N, K3_WORD_MIN, "max+1 wrap");

    /* MIN - 1 wraps to MAX and reports a -1 carry. */
    carry = 42;
    CHECK_EQ_I64(bt_sub(min, one, N, out, &carry), BT_OVERFLOW);
    CHECK_EQ_I64(carry, -1);
    check_value(out, N, K3_WORD_MAX, "min-1 wrap");

    /* MAX + MIN == 0 with no carry. */
    carry = 42;
    CHECK_EQ_I64(bt_add(max, min, N, out, &carry), BT_OK);
    CHECK_EQ_I64(carry, 0);
    check_value(out, N, 0, "max+min");

    /* MIN - MAX == -MAX*2+... : verify via the reference. */
    carry = 42;
    int64_t exact = K3_WORD_MIN - K3_WORD_MAX;
    int64_t wrapped = reference_wrap(exact, N);
    CHECK_EQ_I64(bt_sub(min, max, N, out, &carry), BT_OVERFLOW);
    CHECK_EQ_I64(carry, (exact - wrapped) / radix);
    check_value(out, N, wrapped, "min-max");

    /* -MAX is representable, -MIN is not. */
    bt_neg(max, N, out);
    check_value(out, N, K3_WORD_MIN, "neg max");
    bt_neg(min, N, out);
    check_value(out, N, K3_WORD_MAX, "neg min");
}

static uint64_t rng_state = UINT64_C(0x9e3779b97f4a7c15);

static uint64_t rng_next(void)
{
    uint64_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return x;
}

static int64_t random_full_word(void)
{
    /* Uniform-ish over the full symmetric 27-trit range. */
    uint64_t span = (uint64_t)(2 * K3_WORD_MAX) + 1;
    return (int64_t)(rng_next() % span) - K3_WORD_MAX;
}

static int64_t random_small_word(void)
{
    /* Bounded so that products stay inside int64_t. */
    return (int64_t)(rng_next() % UINT64_C(2000000001)) - 1000000000;
}

static void test_random_27(void)
{
    enum { N = K3_TRITS, ITERATIONS = 20000 };
    const int64_t radix = pow3i(N);
    trit_t a[N];
    trit_t b[N];

    for (int iteration = 0; iteration < ITERATIONS; ++iteration) {
        int64_t av = random_full_word();
        int64_t bv = random_full_word();

        CHECK(bt_from_i64(av, a, N));
        CHECK(bt_from_i64(bv, b, N));

        verify_add_sub_neg(N, radix, a, av, b, bv);

        size_t amount = (size_t)(rng_next() % 28);
        verify_shift(N, a, av, amount);
        verify_shift(N, b, bv, amount);
    }

    for (int iteration = 0; iteration < ITERATIONS; ++iteration) {
        int64_t av = random_small_word();
        int64_t bv = random_small_word();

        CHECK(bt_from_i64(av, a, N));
        CHECK(bt_from_i64(bv, b, N));
        verify_mul(N, radix, a, av, b, bv);
    }
}

static void check_word_conversion(int64_t value)
{
    bt_word word, reference;
    int64_t back;
    CHECK(bt_word_from_i64(value, &word) ==
          bt_from_i64(value, reference.t, K3_TRITS));
    CHECK(memcmp(word.t, reference.t, K3_TRITS) == 0);
    CHECK(bt_word_to_i64(&word, &back));
    CHECK_EQ_I64(back, value < K3_WORD_MIN || value > K3_WORD_MAX ? 0 : value);
}

static void test_word_conversion(void)
{
    const int64_t edges[] = {INT64_MIN, K3_WORD_MIN - 1, K3_WORD_MIN,
                             K3_WORD_MAX, K3_WORD_MAX + 1, INT64_MAX};
    for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i)
        check_word_conversion(edges[i]);
    for (int64_t v = K3_TRYTE_MIN; v <= K3_TRYTE_MAX; ++v) {
        check_word_conversion(v);
        check_word_conversion(v * 19683);
        check_word_conversion(v * 19683 * 19683);
        check_word_conversion(random_full_word());
    }
    for (size_t i = 0; i < K3_TRITS; ++i) {
        bt_word word = {{0}};
        for (int d = INT8_MIN; d <= INT8_MAX; ++d) {
            if (d >= -1 && d <= 1) continue;
            int64_t back = 1;
            word.t[i] = (trit_t)d;
            CHECK(!bt_word_to_i64(&word, &back));
            CHECK_EQ_I64(back, 0);
        }
    }
}

int main(void)
{
    test_conversion_4();
    test_conversion_27();
    test_trytes();
    test_ranges();
    test_exhaustive_4();
    test_edges_27();
    test_boundaries_27();
    test_random_27();
    test_word_conversion();

    printf("test_ternary: %lu checks, %lu failures\n", checks, failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

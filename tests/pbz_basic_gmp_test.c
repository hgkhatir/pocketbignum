
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <gmp.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;
static unsigned long failures;

#define CHECK(cond, message) do { \
    ++checks; \
    if (!(cond)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s (line %d)\n", message, __LINE__); \
    } \
} while (0)

static int equal_pbz_mpz(pbz_srcptr actual, mpz_srcptr expected)
{
    char actual_buf[8192];
    char expected_buf[8192];

    if (!pbz_get_str(actual_buf, 16, actual))
        return 0;

    if (!mpz_get_str(expected_buf, 16, expected))
        return 0;

    return strcmp(actual_buf, expected_buf) == 0;
}

static void test_set_and_set_ui(void)
{
    static const char *values[] = {
        "0", "1", "-1", "2", "-2",
        "123456789", "-123456789",
        "18446744073709551615",
        "-18446744073709551615",
        "340282366920938463463374607431768211455",
        "-340282366920938463463374607431768211455"
    };

    static const unsigned long unsigned_values[] = {
        0UL, 1UL, 2UL, 127UL, 255UL,
        ULONG_MAX, ULONG_MAX - 1UL,
        ULONG_MAX / 2UL
    };

    pbz_t a, b;
    mpz_t ma, mb;

    pbz_init(a);
    pbz_init(b);
    mpz_inits(ma, mb, NULL);

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        CHECK(pbz_set_str(a, values[i], 10) == 0,
              "pbz_set_str test input");

        CHECK(mpz_set_str(ma, values[i], 10) == 0,
              "GMP set_str test input");

        pbz_set(b, a);
        mpz_set(mb, ma);

        CHECK(equal_pbz_mpz(b, mb), "pbz_set");

        /* Self-assignment must preserve the value. */
        pbz_set(a, a);
        mpz_set(ma, ma);

        CHECK(equal_pbz_mpz(a, ma), "pbz_set self-assignment");
    }

    for (size_t i = 0;
         i < sizeof(unsigned_values) / sizeof(unsigned_values[0]);
         ++i) {
        unsigned long u = unsigned_values[i];

        pbz_set_ui(a, u);
        mpz_set_ui(ma, u);

        CHECK(equal_pbz_mpz(a, ma), "pbz_set_ui");
    }

    mpz_clears(ma, mb, NULL);
    pbz_clear(a);
    pbz_clear(b);
}

static void test_sub_ui(void)
{
    static const char *values[] = {
        "0", "1", "-1", "2", "-2",
        "18446744073709551615",
        "-18446744073709551615",
        "340282366920938463463374607431768211455",
        "-340282366920938463463374607431768211455"
    };

    static const unsigned long subtrahends[] = {
        0UL, 1UL, 2UL, 3UL, 127UL, 255UL,
        ULONG_MAX / 2UL, ULONG_MAX - 1UL, ULONG_MAX
    };

    pbz_t a, result;
    mpz_t ma, expected;

    pbz_init(a);
    pbz_init(result);
    mpz_inits(ma, expected, NULL);

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        CHECK(pbz_set_str(a, values[i], 10) == 0,
              "pbz_sub_ui input");

        CHECK(mpz_set_str(ma, values[i], 10) == 0,
              "GMP sub_ui input");

        for (size_t j = 0;
             j < sizeof(subtrahends) / sizeof(subtrahends[0]);
             ++j) {
            unsigned long b = subtrahends[j];

            /* Distinct destination. */
            pbz_sub_ui(result, a, b);
            mpz_sub_ui(expected, ma, b);

            CHECK(equal_pbz_mpz(result, expected),
                  "pbz_sub_ui distinct destination");

            /* In-place destination: r == a. */
            pbz_set(result, a);
            mpz_set(expected, ma);

            pbz_sub_ui(result, result, b);
            mpz_sub_ui(expected, expected, b);

            CHECK(equal_pbz_mpz(result, expected),
                  "pbz_sub_ui in-place");
        }
    }

    mpz_clears(ma, expected, NULL);
    pbz_clear(a);
    pbz_clear(result);
}

static void test_cmp_and_sgn(void)
{
    static const char *values[] = {
        "-340282366920938463463374607431768211455",
        "-18446744073709551615",
        "-4294967296",
        "-2", "-1", "0", "1", "2",
        "4294967296",
        "18446744073709551615",
        "340282366920938463463374607431768211455"
    };

    pbz_t a, b;
    mpz_t ma, mb;

    pbz_init(a);
    pbz_init(b);
    mpz_inits(ma, mb, NULL);

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        CHECK(pbz_set_str(a, values[i], 10) == 0,
              "pbz_cmp input a");

        CHECK(mpz_set_str(ma, values[i], 10) == 0,
              "GMP cmp input a");

        CHECK(pbz_sgn(a) == mpz_sgn(ma), "pbz_sgn");

        for (size_t j = 0; j < sizeof(values) / sizeof(values[0]); ++j) {
            CHECK(pbz_set_str(b, values[j], 10) == 0,
                  "pbz_cmp input b");

            CHECK(mpz_set_str(mb, values[j], 10) == 0,
                  "GMP cmp input b");

            int actual = pbz_cmp(a, b);
            int expected = mpz_cmp(ma, mb);

            CHECK((actual < 0) == (expected < 0) &&
                  (actual > 0) == (expected > 0),
                  "pbz_cmp");
        }
    }

    mpz_clears(ma, mb, NULL);
    pbz_clear(a);
    pbz_clear(b);
}

int main(void)
{
    test_set_and_set_ui();
    test_sub_ui();
    test_cmp_and_sgn();

    printf("Checks: %lu\n", checks);
    printf("Failures: %lu\n", failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

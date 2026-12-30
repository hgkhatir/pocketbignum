#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", msg); \
    } \
} while (0)

static void compare_gmp(pbz_srcptr actual, mpz_srcptr expected,
                        const char *msg)
{
    char *ps = pbz_get_str(NULL, 10, actual);
    char *gs = mpz_get_str(NULL, 10, expected);

    CHECK(ps && gs && strcmp(ps, gs) == 0, msg);

    if (ps) pbn_free_fn(ps, strlen(ps) + 1);
    if (gs) free(gs);
}

static void test_values(void)
{
    static const char *values[] = {
        "0", "1", "-1", "2", "-2",
        "18446744073709551615",
        "-18446744073709551615",
        "18446744073709551616",
        "-18446744073709551616",
        "123456789012345678901234567890",
        "-123456789012345678901234567890"
    };

    pbz_t src, dst;
    mpz_t expected;
    size_t i;

    pbz_inits(src, dst, NULL);
    mpz_init(expected);

    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        pbz_set_str(src, values[i], 10);
        mpz_set_str(expected, values[i], 10);

        pbz_set(dst, src);
        compare_gmp(dst, expected, "separate destination");

        /* Self-assignment must preserve the value. */
        pbz_set(src, src);
        compare_gmp(src, expected, "self-assignment");

        /* Reuse a destination previously holding another value. */
        pbz_set(dst, src);
        compare_gmp(dst, expected, "destination reuse");
    }

    pbz_clears(src, dst, NULL);
    mpz_clear(expected);
}

static void test_read_only_source(void)
{
    pbn_limb borrowed[2] = {
        (pbn_limb)0x1234,
        (pbn_limb)0x5678
    };
    pbn_limb original[2] = { borrowed[0], borrowed[1] };

    pbz_t view, dst;
    mpz_t expected;

    pbz_inits(view, dst, NULL);
    mpz_init(expected);

    mpz_set_ui(expected, 0x5678);
    mpz_mul_2exp(expected, expected, PBN_B);
    mpz_add_ui(expected, expected, 0x1234);

    pbz_roinit_n(view, borrowed, 2);

    pbz_set(dst, view);
    compare_gmp(dst, expected, "copy positive read-only view");

    /* The borrowed source must remain unchanged. */
    CHECK(borrowed[0] == original[0] &&
          borrowed[1] == original[1],
          "positive borrowed limbs unchanged");

    pbz_roinit_n(view, borrowed, -2);
    mpz_neg(expected, expected);

    pbz_set(dst, view);
    compare_gmp(dst, expected, "copy negative read-only view");

    CHECK(borrowed[0] == original[0] &&
          borrowed[1] == original[1],
          "negative borrowed limbs unchanged");

    pbz_clear(view);
    pbz_clear(dst);
    mpz_clear(expected);
}

int main(void)
{
    test_values();
    test_read_only_source();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

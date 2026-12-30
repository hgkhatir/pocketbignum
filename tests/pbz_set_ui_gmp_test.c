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
    static const unsigned long values[] = {
        0UL, 1UL, 2UL, 7UL, 255UL,
        ULONG_MAX / 2, ULONG_MAX - 1, ULONG_MAX
    };

    pbz_t x;
    mpz_t expected;
    size_t i;

    pbz_init(x);
    mpz_init(expected);

    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        /* Reuse a destination holding a negative multi-limb value. */
        pbz_set_str(x, "-123456789012345678901234567890", 10);

        pbz_set_ui(x, values[i]);
        mpz_set_ui(expected, values[i]);
        compare_gmp(x, expected, "pbz_set_ui matches GMP");

        /* Repeat assignment to an already correctly sized destination. */
        pbz_set_ui(x, values[i]);
        compare_gmp(x, expected, "repeated assignment");
    }

    pbz_clear(x);
    mpz_clear(expected);
}

static void test_limb_boundaries(void)
{
    pbz_t x;
    mpz_t expected;
    pbn_limb values[] = {
        0, 1, 2, 3,
        (pbn_limb)~(pbn_limb)0,
        (pbn_limb)1 << (PBN_B - 1)
    };
    size_t i;

    pbz_init(x);
    mpz_init(expected);

    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        unsigned long value = (unsigned long)values[i];

        pbz_set_ui(x, value);
        mpz_set_ui(expected, value);
        compare_gmp(x, expected, "limb boundary conversion");
    }

    pbz_clear(x);
    mpz_clear(expected);
}

int main(void)
{
    test_values();
    test_limb_boundaries();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

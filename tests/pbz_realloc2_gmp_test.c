#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>

static int checks, failures;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", msg); \
    } \
} while (0)

static void compare_realloc(const char *value, unsigned long bits)
{
    pbz_t p;
    mpz_t g, expected;

    pbz_inits(p, NULL);
    mpz_inits(g, expected, NULL);

    pbz_set_str(p, value, 10);
    mpz_set_str(g, value, 10);
    mpz_set(expected, g);

    pbz_realloc2(p, bits);
    mpz_realloc2(g, bits);

    size_t new_limbs =
        bits / GMP_NUMB_BITS + (bits % GMP_NUMB_BITS != 0);

    if (new_limbs == 0)
        new_limbs = 1;

    if (mpz_size(expected) > new_limbs)
        mpz_set_ui(expected, 0);

    CHECK(pbz_cmp(p, (pbz_srcptr)p) == 0,
          "PocketBignum object remains valid");
    CHECK(mpz_cmp(g, expected) == 0,
          "GMP realloc2 expected result");

    /* Compare decimal values without mixing object representations. */
    {
        char *ps = pbz_get_str(NULL, 10, p);
        char *gs = mpz_get_str(NULL, 10, g);
        CHECK(ps && gs && ps && gs && strcmp(ps, gs) == 0,
              "PocketBignum matches GMP after realloc2");
        if (ps) pbn_free_fn(ps, strlen(ps) + 1);
        if (gs) free(gs);
    }

    pbz_clears(p, NULL);
    mpz_clears(g, expected, NULL);
}

static void test_readonly_view(void)
{
    pbn_limb source[2] = { 0x1234, 0x5678 };
    pbz_t view;
    pbz_init(view);
    pbz_roinit_n(view, source, 2);

    pbz_realloc2(view, 2 * PBN_B);

    CHECK(pbz_getlimbn(view, 0) == source[0],
          "realloc2 preserves read-only view low limb");
    CHECK(pbz_getlimbn(view, 1) == source[1],
          "realloc2 preserves read-only view high limb");

    pbz_clear(view);
    CHECK(source[0] == 0x1234 && source[1] == 0x5678,
          "realloc2 view cleanup preserves caller storage");
}

int main(void)
{
    compare_realloc("123456789", 0);
    compare_realloc("-123456789", 0);
    compare_realloc("123456789", 1);
    compare_realloc("-123456789", 1);
    compare_realloc("123456789", 32);
    compare_realloc("-123456789", 32);
    compare_realloc("123456789", 64);
    compare_realloc("-123456789", 64);
    compare_realloc("123456789", 128);
    compare_realloc("-123456789", 128);
    compare_realloc("0", 0);
    compare_realloc("0", 128);

    test_readonly_view();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

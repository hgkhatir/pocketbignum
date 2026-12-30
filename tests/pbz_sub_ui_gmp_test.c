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

static void compare_case(const char *value, unsigned long b, int alias)
{
    pbz_t p, expected;
    mpz_t g;
    char *ps, *gs;

    pbz_inits(p, expected, NULL);
    mpz_init(g);

    pbz_set_str(p, value, 10);
    mpz_set_str(g, value, 10);

    pbz_sub_ui(alias ? p : expected, p, b);
    mpz_sub_ui(g, g, b);

    ps = pbz_get_str(NULL, 10, alias ? p : expected);
    gs = mpz_get_str(NULL, 10, g);

    CHECK(ps && gs && strcmp(ps, gs) == 0,
          "pbz_sub_ui matches GMP");

    if (ps) pbn_free_fn(ps, strlen(ps) + 1);
    if (gs) free(gs);

    pbz_clears(p, expected, NULL);
    mpz_clear(g);
}

int main(void)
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

    static const unsigned long operands[] = {
        0, 1, 2, 7, 255, ULONG_MAX / 2,
        ULONG_MAX - 1, ULONG_MAX
    };

    size_t i, j;
    int alias;

    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
        for (j = 0; j < sizeof(operands) / sizeof(operands[0]); ++j)
            for (alias = 0; alias <= 1; ++alias)
                compare_case(values[i], operands[j], alias);

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

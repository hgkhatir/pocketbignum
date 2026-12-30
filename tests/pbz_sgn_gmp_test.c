#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>

#define VALUE_COUNT 128

static int checks, failures;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", msg); \
    } \
} while (0)

static int sign_of(int x)
{
    return (x > 0) - (x < 0);
}

int main(void)
{
    static const char *fixed[] = {
        "0", "1", "-1", "2", "-2",
        "18446744073709551615",
        "-18446744073709551615",
        "18446744073709551616",
        "-18446744073709551616",
        "123456789012345678901234567890",
        "-123456789012345678901234567890"
    };

    pbz_t values[VALUE_COUNT];
    mpz_t refs[VALUE_COUNT];
    gmp_randstate_t state;
    mpz_t seed;
    size_t count = sizeof(fixed) / sizeof(fixed[0]);
    size_t i;

    for (i = 0; i < VALUE_COUNT; ++i) {
        pbz_init(values[i]);
        mpz_init(refs[i]);
    }

    for (i = 0; i < count; ++i) {
        CHECK(pbz_set_str(values[i], fixed[i], 10) == 0,
              "parse fixed PocketBignum value");
        CHECK(mpz_set_str(refs[i], fixed[i], 10) == 0,
              "parse fixed GMP value");
    }

    gmp_randinit_default(state);
    mpz_init_set_ui(seed, 0x5a17);
    gmp_randseed(state, seed);

    for (i = count; i < VALUE_COUNT; ++i) {
        unsigned long bits = 1 + (unsigned long)((i * 97) % 4096);
        char text[2048];

        mpz_urandomb(refs[i], state, bits);
        if (i & 1)
            mpz_neg(refs[i], refs[i]);

        mpz_get_str(text, 16, refs[i]);
        CHECK(pbz_set_str(values[i], text, 16) == 0,
              "convert random GMP value");
    }

    for (i = 0; i < VALUE_COUNT; ++i) {
        CHECK(pbz_sgn(values[i]) == sign_of(mpz_sgn(refs[i])),
              "pbz_sgn agrees with GMP");
    }

    gmp_randclear(state);
    mpz_clear(seed);

    for (i = 0; i < VALUE_COUNT; ++i) {
        pbz_clear(values[i]);
        mpz_clear(refs[i]);
    }

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

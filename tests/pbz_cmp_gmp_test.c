#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>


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

static void set_from_gmp(pbz_ptr dst, mpz_srcptr src)
{
    char text[2048];

    mpz_get_str(text, 16, src);
    CHECK(pbz_set_str(dst, text, 16) == 0,
          "convert GMP value to PocketBignum");
}

int main(void)
{
    static const char *fixed[] = {
        "0", "1", "-1", "2", "-2",
        "3", "-3", "7", "-7",
        "4294967295", "-4294967295",
        "4294967296", "-4294967296",
        "18446744073709551615", "-18446744073709551615",
        "18446744073709551616", "-18446744073709551616",
        "123456789012345678901234567890",
        "-123456789012345678901234567890",
        "999999999999999999999999999999999999999999999999",
        "-999999999999999999999999999999999999999999999999"
    };

    pbz_t values[VALUE_COUNT];
    mpz_t refs[VALUE_COUNT];
    gmp_randstate_t state;
    mpz_t seed;
    size_t count = sizeof(fixed) / sizeof(fixed[0]);
    size_t i, j;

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

        mpz_urandomb(refs[i], state, bits);
        if (i & 1)
            mpz_neg(refs[i], refs[i]);

        set_from_gmp(values[i], refs[i]);
    }

    /* Every ordered pair, including equal values and opposite signs. */
    for (i = 0; i < VALUE_COUNT; ++i) {
        for (j = 0; j < VALUE_COUNT; ++j) {
            int actual = pbz_cmp(values[i], values[j]);
            int expected = mpz_cmp(refs[i], refs[j]);

            CHECK(sign_of(actual) == sign_of(expected),
                  "pbz_cmp agrees with GMP");
        }

        CHECK(pbz_cmp(values[i], values[i]) == 0,
              "self-comparison is zero");
    }

    /* Scalar comparisons, including zero-length PBZ_TMP_UL temporaries. */
    {
        static const unsigned long unsigned_values[] = {
            0UL, 1UL, 2UL, 0xFFFFFFFFUL, ULONG_MAX
        };

        static const long signed_values[] = {
            0L, 1L, -1L, LONG_MAX, LONG_MIN
        };

        mpz_t scalar;
        mpz_init(scalar);

        for (i = 0; i < VALUE_COUNT; ++i) {
            for (j = 0; j < sizeof(unsigned_values) / sizeof(unsigned_values[0]); ++j) {
                mpz_set_ui(scalar, unsigned_values[j]);

                CHECK(
                    sign_of(pbz_cmp_ui(values[i], unsigned_values[j])) ==
                    sign_of(mpz_cmp(refs[i], scalar)),
                    "pbz_cmp_ui agrees with GMP"
                );
            }

            for (j = 0; j < sizeof(signed_values) / sizeof(signed_values[0]); ++j) {
                mpz_set_si(scalar, signed_values[j]);

                CHECK(
                    sign_of(pbz_cmp_si(values[i], signed_values[j])) ==
                    sign_of(mpz_cmp(refs[i], scalar)),
                    "pbz_cmp_si agrees with GMP"
                );
            }
        }

        mpz_clear(scalar);
    }

    /* Explicit reverse-order consistency. */
    for (i = 0; i < VALUE_COUNT; ++i) {
        for (j = 0; j < VALUE_COUNT; ++j) {
            int ab = sign_of(pbz_cmp(values[i], values[j]));
            int ba = sign_of(pbz_cmp(values[j], values[i]));

            CHECK(ab == -ba, "comparison antisymmetry");
        }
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

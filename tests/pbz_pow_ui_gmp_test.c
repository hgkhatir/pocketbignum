#include <gmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int checks;
static int failures;

static int set_from_mpz(pbz_ptr dst, mpz_srcptr src)
{
    size_t n = mpz_sizeinbase(src, 10) + 3;
    char *buf = malloc(n);
    int rc;

    if (!buf)
        return 0;

    mpz_get_str(buf, 10, src);
    rc = pbz_set_str(dst, buf, 10);
    free(buf);
    return rc == 0;
}

static int compare_with_mpz(pbz_srcptr actual, mpz_srcptr expected)
{
    size_t n = mpz_sizeinbase(expected, 10) + 16;
    char *a = malloc(n);
    char *b = malloc(n);
    int equal = 0;

    if (!a || !b)
        goto done;

    if (!pbz_get_str(a, 10, actual))
        goto done;

    mpz_get_str(b, 10, expected);
    equal = strcmp(a, b) == 0;

done:
    free(a);
    free(b);
    return equal;
}

static void run_case(mpz_srcptr base, unsigned long exponent,
                     const char *description, int alias)
{
    pbz_t b, r;
    mpz_t expected;
    int ok;

    pbz_init(b);
    pbz_init(r);
    mpz_init(expected);

    if (!set_from_mpz(b, base)) {
        fprintf(stderr, "Input conversion failed: %s\n", description);
        failures++;
        goto done;
    }

    mpz_pow_ui(expected, base, exponent);

    if (alias) {
        pbz_set(r, b);
        pbz_pow_ui(r, r, exponent);
    } else {
        pbz_pow_ui(r, b, exponent);
    }

    checks++;
    ok = compare_with_mpz(r, expected);

    if (!ok) {
        size_t n = mpz_sizeinbase(expected, 10) + 32;
        char *actual = malloc(n);
        char *reference = malloc(n);

        if (actual && reference &&
            pbz_get_str(actual, 10, r)) {
            mpz_get_str(reference, 10, expected);
            fprintf(stderr,
                    "FAIL: %s, exponent=%lu, alias=%d\n"
                    "PocketBignum: %s\nGMP: %s\n",
                    description, exponent, alias, actual, reference);
        } else {
            fprintf(stderr, "FAIL: %s (formatting failed)\n",
                    description);
        }

        free(actual);
        free(reference);
        failures++;
    }

done:
    mpz_clear(expected);
    pbz_clear(r);
    pbz_clear(b);
}

int main(void)
{
    gmp_randstate_t rng;
    mpz_t base;
    static const unsigned long exponents[] = {
        0, 1, 2, 3, 4, 5, 7, 8, 15, 16, 31, 32,
        63, 64, 65, 100, 127, 128, 255
    };

    gmp_randinit_mt(rng);
    gmp_randseed_ui(rng, 0x50424e50);
    mpz_init(base);

    /* Random signed bases, varied operand sizes and exponents. */
    for (int i = 0; i < 300; i++) {
        unsigned bits = 1 + (unsigned)(i % (5 * PBN_LIMB_BITS));
        unsigned long e =
            exponents[(unsigned)i %
                      (sizeof(exponents) / sizeof(exponents[0]))];

        mpz_urandomb(base, rng, bits);

        if (i & 1)
            mpz_neg(base, base);

        run_case(base, e, "random signed base", 0);
    }

    /* Powers of two exercise the separated shift component. */
    for (unsigned k = 0; k <= 4 * PBN_LIMB_BITS; k += 7) {
        for (unsigned long e = 1; e <= 17; e += 4) {
            mpz_set_ui(base, 1);
            mpz_mul_2exp(base, base, k);

            run_case(base, e, "positive power of two", 0);

            mpz_neg(base, base);
            run_case(base, e, "negative power of two", 0);
        }
    }

    /* Odd bases exercise the multiplication path without a shift. */
    {
        static const char *values[] = {
            "3",
            "-3",
            "123456789",
            "-123456789",
            "18446744073709551629",
            "-340282366920938463463374607431768211507",
            "1234567890123456789012345678901234567890123456789"
        };

        for (unsigned i = 0;
             i < sizeof(values) / sizeof(values[0]); i++) {
            mpz_set_str(base, values[i], 10);
            run_case(base, 37, "explicit odd base", 0);
            run_case(base, 37, "in-place odd base", 1);
        }
    }

    /* Explicit alias coverage for small and multi-limb bases. */
    mpz_set_str(base, "-98765432109876543210987654321", 10);
    run_case(base, 0, "alias exponent zero", 1);
    run_case(base, 1, "alias exponent one", 1);
    run_case(base, 2, "alias exponent two", 1);
    run_case(base, 17, "alias exponent seventeen", 1);

    printf("PocketBignum integer exponentiation vs GMP\n");
    printf("Checks: %d\n", checks);
    printf("Failures: %d\n", failures);

    mpz_clear(base);
    gmp_randclear(rng);
    return failures ? 1 : 0;
}

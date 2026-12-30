#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>

static unsigned long checks;
static unsigned long failures;

static int is_power_of_two(int base) {
    return (base & (base - 1)) == 0;
}

/* Independent exact digit count using repeated integer division. */
static size_t exact_digits(mpz_srcptr value, unsigned long base) {
    mpz_t t;
    size_t digits = 0;

    mpz_init(t);
    mpz_abs(t, value);

    if (mpz_sgn(t) == 0) {
        mpz_clear(t);
        return 1;
    }

    while (mpz_sgn(t) != 0) {
        mpz_tdiv_q_ui(t, t, base);
        digits++;
    }

    mpz_clear(t);
    return digits;
}

static void check_value(mpz_srcptr value, int base) {
    pbz_t p;
    char *decimal;
    size_t actual, exact, gmp_size;
    int valid;

    decimal = mpz_get_str(NULL, 10, value);
    if (!decimal) {
        fprintf(stderr, "GMP decimal conversion failed\n");
        failures++;
        return;
    }

    pbz_init(p);

    if (pbz_set_str(p, decimal, 10) != 0) {
        fprintf(stderr, "PocketBignum conversion failed: %s\n", decimal);
        failures++;
        free(decimal);
        pbz_clear(p);
        return;
    }

    actual = pbz_sizeinbase(p, base);
    exact = exact_digits(value, (unsigned long)base);
    gmp_size = mpz_sizeinbase(value, base);

    valid = is_power_of_two(base)
        ? actual == exact
        : (actual == exact || actual == exact + 1);

    checks++;

    if (!valid) {
        fprintf(stderr,
                "FAIL PocketBignum: base=%d value=%s actual=%zu exact=%zu\n",
                base, decimal, actual, exact);
        failures++;
    }

    valid = is_power_of_two(base)
        ? gmp_size == exact
        : (gmp_size == exact || gmp_size == exact + 1);

    checks++;

    if (!valid) {
        fprintf(stderr,
                "FAIL GMP oracle: base=%d value=%s GMP=%zu exact=%zu\n",
                base, decimal, gmp_size, exact);
        failures++;
    }

    free(decimal);
    pbz_clear(p);
}

int main(void) {
    static const char *values[] = {
        "0", "1", "-1", "2", "-2", "3", "-3",
        "9", "-9", "10", "-10",
        "127", "-127", "128", "-128",
        "255", "-255", "256", "-256",
        "4294967295", "-4294967295",
        "18446744073709551615", "-18446744073709551615",
        "18446744073709551616", "-18446744073709551616",
        "123456789012345678901234567890",
        "-123456789012345678901234567890"
    };

    gmp_randstate_t state;
    mpz_t x, power;
    size_t i;
    int base;

    mpz_init(x);
    mpz_init(power);
    gmp_randinit_mt(state);
    gmp_randseed_ui(state, 0x5A17B1UL);

    /* Fixed values, every supported base. */
    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if (mpz_set_str(x, values[i], 10) != 0) {
            fprintf(stderr, "Invalid test value: %s\n", values[i]);
            failures++;
            continue;
        }

        for (base = 2; base <= 62; ++base)
            check_value(x, base);
    }

    /* Powers of every base and immediate neighbors. */
    for (base = 2; base <= 62; ++base) {
        unsigned long exponent;

        mpz_set_ui(power, 1);

        for (exponent = 1; exponent <= 300; ++exponent) {
            mpz_mul_ui(power, power, (unsigned long)base);

            mpz_sub_ui(x, power, 1);
            check_value(x, base);

            check_value(power, base);

            mpz_add_ui(x, power, 1);
            check_value(x, base);

            mpz_neg(x, x);
            check_value(x, base);
        }
    }

    /* Deterministic random integers of varying bit lengths. */
    for (i = 0; i < 500; ++i) {
        unsigned long bits = 1 + (unsigned long)((i * 7919UL) % 8192UL);

        mpz_urandomb(x, state, bits);
        if (i & 1)
            mpz_neg(x, x);

        for (base = 2; base <= 62; ++base)
            check_value(x, base);
    }

    gmp_randclear(state);
    mpz_clear(power);
    mpz_clear(x);

    printf("Checks: %lu\nFailures: %lu\n", checks, failures);
    return failures ? 1 : 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gmp.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

int main(void) {
    static const unsigned long cases[] = {
        0, 1, 2, 12, 13, 19, 20, 21,
        31, 32, 63, 64, 100, 150,
        198, 199, 200, 201, 202, 255,
        256, 500, 1000, 2000
    };

    pbz_t actual;
    mpz_t expected;
    char actual_str[10000];
    char expected_str[10000];
    unsigned long i;
    unsigned checks = 0, failures = 0;

    pbz_init(actual);
    mpz_init(expected);

    puts("PocketBignum factorial vs GMP");

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        unsigned long n = cases[i];

        pbz_fac_ui(actual, n);
        mpz_fac_ui(expected, n);

        if (!pbz_get_str(actual_str, 10, actual) ||
            !mpz_get_str(expected_str, 10, expected)) {
            fprintf(stderr, "String conversion failed for n=%lu\n", n);
            ++failures;
        } else if (strcmp(actual_str, expected_str) != 0) {
            fprintf(stderr, "Mismatch for %lu!\n", n);
            fprintf(stderr, "PocketBignum: %s\n", actual_str);
            fprintf(stderr, "GMP:          %s\n", expected_str);
            ++failures;
        }

        ++checks;
    }

    pbz_clear(actual);
    mpz_clear(expected);

    printf("Checks: %u\nFailures: %u\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

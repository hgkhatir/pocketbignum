#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DIGITS 10000

static int check_case(const char *input, const char *label) {
    pbz_t actual;
    mpz_t expected;
    char *actual_str = malloc(DIGITS + 2);
    char *expected_str;

    if (!actual_str) {
        fprintf(stderr, "FAIL %s: test allocation failed\n", label);
        return 0;
    }

    pbz_init(actual);
    mpz_init(expected);

    if (mpz_set_str(expected, input, 10) != 0) {
        fprintf(stderr, "FAIL %s: GMP input conversion failed\n", label);
        free(actual_str);
        pbz_clear(actual);
        mpz_clear(expected);
        return 0;
    }

    if (pbz_set_str(actual, input, 10) != 0) {
        fprintf(stderr, "FAIL %s: PocketBignum input conversion failed\n",
                label);
        free(actual_str);
        pbz_clear(actual);
        mpz_clear(expected);
        return 0;
    }

    expected_str = mpz_get_str(NULL, 10, expected);

    if (!expected_str) {
        fprintf(stderr, "FAIL %s: GMP output allocation failed\n", label);
        free(actual_str);
        pbz_clear(actual);
        mpz_clear(expected);
        return 0;
    }

    if (!pbz_get_str(actual_str, 10, actual)) {
        fprintf(stderr, "FAIL %s: PocketBignum output conversion failed\n",
                label);
        free(expected_str);
        free(actual_str);
        pbz_clear(actual);
        mpz_clear(expected);
        return 0;
    }

    int ok = strcmp(actual_str, expected_str) == 0;

    if (!ok)
        fprintf(stderr, "FAIL %s: converted values differ\n", label);

    free(expected_str);
    free(actual_str);
    pbz_clear(actual);
    mpz_clear(expected);
    return ok;
}

int main(void) {
    char *positive = malloc(DIGITS + 1);
    char *negative = malloc(DIGITS + 2);
    int failures = 0;

    if (!positive || !negative) {
        fprintf(stderr, "Test input allocation failed\n");
        free(positive);
        free(negative);
        return 2;
    }

    /* Deterministic nonzero-leading decimal input. */
    positive[0] = '9';
    for (size_t i = 1; i < DIGITS; ++i)
        positive[i] = (char)('0' + ((i * 7 + 3) % 10));
    positive[DIGITS] = '\0';

    negative[0] = '-';
    memcpy(negative + 1, positive, DIGITS + 1);

    failures += !check_case(positive, "positive recursive decimal");
    failures += !check_case(negative, "negative recursive decimal");

    free(positive);
    free(negative);

    printf("Recursive decimal parsing tests: 2\n");
    printf("Failures: %d\n", failures);

    return failures ? 1 : 0;
}

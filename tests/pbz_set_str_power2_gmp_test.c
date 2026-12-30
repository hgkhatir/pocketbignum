#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
static int checks = 0;

static void test_base(int base) {
    const size_t nd = 3000;
    char *input = malloc(nd + 2);
    char *actual = NULL;
    char *expected = NULL;
    pbz_t pbn;
    mpz_t gmp;
    size_t i;

    if (!input) {
        printf("FAIL: allocation for base %d\n", base);
        failures++;
        return;
    }

    input[0] = '1';
    for (i = 1; i < nd; i++) {
        unsigned d = (unsigned)((i * 7 + 3) % (size_t)base);
        input[i] = d < 10 ? (char)('0' + d) : (char)('A' + d - 10);
    }
    input[nd] = '\0';

    pbz_init(pbn);
    mpz_init(gmp);

    if (pbz_set_str(pbn, input, base) != 0 ||
        mpz_set_str(gmp, input, base) != 0) {
        printf("FAIL: parse base %d\n", base);
        failures++;
        goto cleanup;
    }

    /* Both formatters write into caller-provided buffers. */
    actual = malloc(nd * 2 + 2);
    expected = malloc(nd * 2 + 2);

    if (!actual || !expected ||
        !pbz_get_str(actual, 10, pbn) ||
        !mpz_get_str(expected, 10, gmp)) {
        printf("FAIL: formatting base %d\n", base);
        failures++;
        goto cleanup;
    }

    checks++;
    if (!actual || !expected || strcmp(actual, expected) != 0) {
        printf("FAIL: value mismatch for base %d\n", base);
        failures++;
    }

cleanup:
    free(actual);
    free(expected);
    mpz_clear(gmp);
    pbz_clear(pbn);
    free(input);
}

static void test_invalid_input_preserves_destination(void) {
    pbz_t x;
    char *before = malloc(128);
    char *after = malloc(128);
    int rc;

    pbz_init(x);
    pbz_set_str(x, "123456789012345678901234567890", 10);

    if (!before || !after ||
        !pbz_get_str(before, 10, x)) {
        printf("FAIL: formatting initial destination\n");
        failures++;
        free(before);
        free(after);
        pbz_clear(x);
        return;
    }

    rc = pbz_set_str(x, "123456789Z", 10);

    if (!pbz_get_str(after, 10, x)) {
        printf("FAIL: formatting destination after invalid input\n");
        failures++;
        free(before);
        free(after);
        pbz_clear(x);
        return;
    }

    checks++;
    if (rc != -1 || !before || !after || strcmp(before, after) != 0) {
        printf("FAIL: invalid input changed destination\n");
        failures++;
    }

    free(before);
    free(after);
    pbz_clear(x);
}

int main(void) {
    test_base(2);
    test_base(4);
    test_base(8);
    test_base(16);
    test_base(32);
    test_invalid_input_preserves_destination();

    printf("Power-of-two parser checks: %d\n", checks);
    printf("Failures: %d\n", failures);
    return failures ? 1 : 0;
}

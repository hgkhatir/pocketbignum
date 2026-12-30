#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <gmp.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static unsigned checks;
static unsigned failures;

static void check_equal(const char *name, pbz_srcptr got, mpz_srcptr expected)
{
    char *s = pbz_get_str(NULL, 10, got);
    char *e = mpz_get_str(NULL, 10, expected);

    checks++;

    if (!s || !e || strcmp(s, e) != 0) {
        fprintf(stderr, "FAIL: %s\n  PocketBignum: %s\n  GMP: %s\n",
                name, s ? s : "(null)", e ? e : "(null)");
        failures++;
    }

    if (s) pbf_free_str(s);
    if (e) free(e);
}

static void test_gcd_case(const char *name, const char *as, const char *bs,
                          int alias)
{
    pbz_t a, b, g;
    mpz_t ma, mb, mg;

    pbz_inits(a, b, g, (pbz_ptr)NULL);
    mpz_inits(ma, mb, mg, NULL);

    if (pbz_set_str(a, as, 10) != 0 ||
        pbz_set_str(b, bs, 10) != 0 ||
        mpz_set_str(ma, as, 10) != 0 ||
        mpz_set_str(mb, bs, 10) != 0) {
        fprintf(stderr, "Input conversion failed: %s\n", name);
        failures++;
        goto done;
    }

    mpz_gcd(mg, ma, mb);

    if (alias == 1) {
        pbz_gcd(a, a, b);
        check_equal(name, a, mg);
    } else if (alias == 2) {
        pbz_gcd(b, a, b);
        check_equal(name, b, mg);
    } else {
        pbz_gcd(g, a, b);
        check_equal(name, g, mg);
    }

done:
    pbz_clears(a, b, g, (pbz_ptr)NULL);
    mpz_clears(ma, mb, mg, NULL);
}

static void test_gcd_ui(const char *name, const char *as, unsigned long b)
{
    pbz_t a, g;
    mpz_t ma, mg;
    unsigned long expected, got;

    pbz_inits(a, g, (pbz_ptr)NULL);
    mpz_inits(ma, mg, NULL);

    if (pbz_set_str(a, as, 10) != 0 ||
        mpz_set_str(ma, as, 10) != 0) {
        fprintf(stderr, "Input conversion failed: %s\n", name);
        failures++;
        goto done;
    }

    expected = mpz_gcd_ui(mg, ma, b);
    got = pbz_gcd_ui(g, a, b);

    checks++;
    if (got != expected) {
        fprintf(stderr, "FAIL: %s return value: %lu != %lu\n",
                name, got, expected);
        failures++;
    }

    check_equal(name, g, mg);

done:
    pbz_clears(a, g, (pbz_ptr)NULL);
    mpz_clears(ma, mg, NULL);
}

int main(void)
{
    char *large_a = malloc(100001);
    char *large_b = malloc(100001);

    if (!large_a || !large_b) return EXIT_FAILURE;

    /* Sign, zero, equality, ordering, and result aliasing. */
    test_gcd_case("negative-negative", "-123456789012345", "-9876543210", 0);
    test_gcd_case("negative-positive", "-123456789012345", "9876543210", 0);
    test_gcd_case("zero-zero", "0", "0", 0);
    test_gcd_case("zero-negative", "0", "-9876543210", 0);
    test_gcd_case("negative-zero", "-123456789012345", "0", 0);
    test_gcd_case("equal-negative", "-123456789012345", "-123456789012345", 0);
    test_gcd_case("reversed", "9876543210", "123456789012345", 0);
    test_gcd_case("alias-a", "-123456789012345", "9876543210", 1);
    test_gcd_case("alias-b", "-123456789012345", "9876543210", 2);

    /* Threshold neighborhood: 999, 1000, and 1001 limbs. */
    for (int limbs = 999; limbs <= 1001; limbs++) {
        size_t digits = (size_t)limbs * (PBN_B == 64 ? 20 : 10) + 1;
        if (digits >= 100001) {
            fprintf(stderr, "Large test input too big\n");
            return EXIT_FAILURE;
        }

        for (size_t i = 0; i < digits - 1; i++) {
            large_a[i] = '9';
            large_b[i] = '7';
        }
        large_a[digits - 1] = '\0';
        large_b[digits - 1] = '\0';

        char name[64];
        snprintf(name, sizeof(name), "threshold-%d-limbs", limbs);
        test_gcd_case(name, large_a, large_b, 0);
    }

    /* gcd_ui: zero, negative input, and machine-integer boundaries. */
    test_gcd_ui("gcd-ui-zero", "0", ULONG_MAX);
    test_gcd_ui("gcd-ui-negative", "-123456789", 987654321UL);
    test_gcd_ui("gcd-ui-large", "18446744073709551616", ULONG_MAX);

    free(large_a);
    free(large_b);

    printf("GCD edge differential checks: %u\n", checks);
    printf("Failures: %u\n", failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

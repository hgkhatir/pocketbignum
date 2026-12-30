#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define HGCD_MIN_LIMBS 1000

static void load_pbn(pbz_ptr x, mpz_srcptr z) {
    char *s = mpz_get_str(NULL, 10, z);

    if (!s) {
        fprintf(stderr, "GMP string allocation failed\n");
        exit(2);
    }

    if (pbz_set_str(x, s, 10) != 0) {
        fprintf(stderr, "PocketBignum conversion failed\n");
        free(s);
        exit(2);
    }

    free(s);
}

static int compare_result(pbz_srcptr actual, mpz_srcptr expected,
                          const char *label) {
    size_t an = pbz_sizeinbase(actual, 10) + 3;
    size_t en = mpz_sizeinbase(expected, 10) + 3;
    size_t n = an > en ? an : en;
    char *as = malloc(n);
    char *es = malloc(n);
    int ok;

    if (!as || !es) {
        fprintf(stderr, "Test string allocation failed\n");
        exit(2);
    }

    pbz_get_str(as, 10, actual);
    mpz_get_str(es, 10, expected);

    ok = strcmp(as, es) == 0;

    if (!ok)
        fprintf(stderr, "FAIL %s\nPocketBignum=%s\nGMP=%s\n",
                label, as, es);

    free(as);
    free(es);
    return ok;
}

static int check_case(pbz_ptr a, pbz_ptr b, pbz_ptr g,
                      mpz_srcptr za, mpz_srcptr zb,
                      mpz_ptr expected, const char *label,
                      int require_hgcd) {
    load_pbn(a, za);
    load_pbn(b, zb);

    if (require_hgcd &&
        (SIZ(a) < HGCD_MIN_LIMBS || SIZ(b) < HGCD_MIN_LIMBS)) {
        fprintf(stderr, "FAIL %s: HGCD threshold not reached (%ld, %ld)\n",
                label, (long)SIZ(a), (long)SIZ(b));
        return 0;
    }

    mpz_gcd(expected, za, zb);
    pbz_gcd(g, a, b);

    return compare_result(g, expected, label);
}


/* Construct a decimal operand with an exact, subsequently verified limb count. */
static int make_threshold_operand(mpz_ptr z, unsigned limbs, char last_digit) {
    size_t digits =
        (size_t)ceil((double)limbs * PBN_B * log10(2.0)) - 1;
    char *s = malloc(digits + 1);
    int ok;

    if (!s) {
        fprintf(stderr, "Threshold operand allocation failed\n");
        exit(2);
    }

    memset(s, '9', digits);
    s[digits - 1] = last_digit;
    s[digits] = '\0';

    ok = mpz_set_str(z, s, 10) == 0;
    free(s);
    return ok;
}

static int check_threshold_case(pbz_ptr a, pbz_ptr b, pbz_ptr g,
                                mpz_ptr za, mpz_ptr zb, mpz_ptr expected,
                                unsigned a_limbs, unsigned b_limbs,
                                const char *label) {
    int require_hgcd =
        a_limbs >= HGCD_MIN_LIMBS && b_limbs >= HGCD_MIN_LIMBS;

    if (!make_threshold_operand(za, a_limbs, '9') ||
        !make_threshold_operand(zb, b_limbs, '7')) {
        fprintf(stderr, "FAIL %s: GMP operand construction\n", label);
        return 0;
    }

    load_pbn(a, za);
    load_pbn(b, zb);

    if (SIZ(a) != (int)a_limbs || SIZ(b) != (int)b_limbs) {
        fprintf(stderr,
                "FAIL %s: expected limb counts %u/%u, got %ld/%ld\n",
                label, a_limbs, b_limbs,
                (long)SIZ(a), (long)SIZ(b));
        return 0;
    }

    return check_case(a, b, g, za, zb, expected, label, require_hgcd);
}

int main(void) {
    static const unsigned limb_sizes[][2] = {
        {1000, 1000},
        {1200, 1001},
        {2000, 1500}
    };

    gmp_randstate_t state;
    mpz_t za, zb, factor, u, v, expected;
    pbz_t a, b, g;
    unsigned i;
    int checks = 0, failures = 0;

    gmp_randinit_mt(state);
    gmp_randseed_ui(state, 0x48474344UL);

    mpz_inits(za, zb, factor, u, v, expected, NULL);
    pbz_init(a);
    pbz_init(b);
    pbz_init(g);

    /* Exact ordinary-GCD / HGCD threshold boundary cases. */
    {
        static const unsigned sizes[][2] = {
            {999, 999},
            {999, 1000},
            {1000, 1000},
            {1000, 1001},
            {1001, 1001}
        };
        unsigned j;

        for (j = 0; j < sizeof(sizes) / sizeof(sizes[0]); ++j) {
            char label[80];

            snprintf(label, sizeof(label), "threshold %u/%u",
                     sizes[j][0], sizes[j][1]);

            failures += !check_threshold_case(
                a, b, g, za, zb, expected,
                sizes[j][0], sizes[j][1], label);
            ++checks;
        }
    }

    /* Random operands: both must enter the HGCD branch. */
    for (i = 0; i < sizeof(limb_sizes) / sizeof(limb_sizes[0]); ++i) {
        unsigned abits = limb_sizes[i][0] * 64;
        unsigned bbits = limb_sizes[i][1] * 64;

        mpz_urandomb(za, state, abits);
        mpz_urandomb(zb, state, bbits);

        mpz_setbit(za, abits - 1);
        mpz_setbit(zb, bbits - 1);

        failures += !check_case(a, b, g, za, zb, expected,
                                "random HGCD", 1);
        ++checks;

        failures += !check_case(a, b, g, zb, za, expected,
                                "reversed random HGCD", 1);
        ++checks;
    }

    /* Equal large operands. */
    mpz_urandomb(za, state, 1100 * 64);
    mpz_setbit(za, 1100 * 64 - 1);
    mpz_set(zb, za);

    failures += !check_case(a, b, g, za, zb, expected,
                            "equal operands", 1);
    ++checks;

    /* Construct operands with a known large common factor. */
    mpz_urandomb(factor, state, 512 * 64);
    mpz_setbit(factor, 512 * 64 - 1);
    mpz_setbit(factor, 0);

    mpz_urandomb(u, state, 600 * 64);
    mpz_urandomb(v, state, 650 * 64);
    mpz_setbit(u, 600 * 64 - 1);
    mpz_setbit(v, 650 * 64 - 1);

    mpz_mul(za, factor, u);
    mpz_mul(zb, factor, v);

    failures += !check_case(a, b, g, za, zb, expected,
                            "known common factor", 1);
    ++checks;

    /* Output aliases first input. */
    load_pbn(a, za);
    load_pbn(b, zb);
    mpz_gcd(expected, za, zb);
    pbz_gcd(a, a, b);

    failures += !compare_result(a, expected, "output aliases a");
    ++checks;

    /* Output aliases second input. */
    load_pbn(a, za);
    load_pbn(b, zb);
    pbz_gcd(b, a, b);

    failures += !compare_result(b, expected, "output aliases b");
    ++checks;

    pbz_clear(a);
    pbz_clear(b);
    pbz_clear(g);
    mpz_clears(za, zb, factor, u, v, expected, NULL);
    gmp_randclear(state);

    printf("PocketBignum HGCD vs GMP\n");
    printf("Threshold: %d limbs\n", HGCD_MIN_LIMBS);
    printf("Checks: %d\nFailures: %d\n", checks, failures);

    return failures ? 1 : 0;
}

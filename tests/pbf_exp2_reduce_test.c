#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>

#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define INPUT_PREC 512
#define REF_PREC   4096

static unsigned long checks;
static unsigned long failures;

#define CHECK(name, condition) do { \
    ++checks; \
    if (!(condition)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", name); \
    } \
} while (0)

/* Convert a finite PBF value to MPFR exactly using its binary digits. */
static int pbf_to_mpfr_exact(mpfr_ptr dst, pbf_srcptr src)
{
    long e;
    char *digits = pbf_get_str(
        NULL, &e, 2, pbf_get_prec(src), src, PBF_RNDN
    );

    if (!digits)
        return -1;

    size_t n = strlen(digits);
    size_t ndigits = n - (digits[0] == '-' ? 1 : 0);

    if (mpfr_set_str(dst, digits, 2, MPFR_RNDN) != 0) {
        pbf_free_str(digits);
        return -1;
    }

    long shift = e - (long)ndigits;

    if (shift >= 0)
        mpfr_mul_2si(dst, dst, shift, MPFR_RNDN);
    else
        mpfr_div_2si(dst, dst, -shift, MPFR_RNDN);

    pbf_free_str(digits);
    return 0;
}

/*
 * MPFR oracle:
 *
 * 1. Construct an outward-rounded interval for x/ln(2).
 * 2. Require both endpoints to round to the same nearest-even integer.
 * 3. Construct an outward-rounded interval for x-k*ln(2).
 *
 * The input x is the exact PBF value, not the original decimal string.
 */
static int mpfr_reduce_reference(
    mpfr_srcptr x,
    long *k,
    mpfr_ptr rem_lo,
    mpfr_ptr rem_hi)
{
    mpfr_t ln_lo, ln_hi;
    mpfr_t q_lo, q_hi;
    mpfr_t prod_lo, prod_hi;
    long kl, kh;
    int ok = 0;

    mpfr_inits2(
        REF_PREC,
        ln_lo, ln_hi,
        q_lo, q_hi,
        prod_lo, prod_hi,
        (mpfr_ptr)0
    );

    mpfr_const_log2(ln_lo, MPFR_RNDD);
    mpfr_const_log2(ln_hi, MPFR_RNDU);

    if (mpfr_sgn(x) >= 0) {
        mpfr_div(q_lo, x, ln_hi, MPFR_RNDD);
        mpfr_div(q_hi, x, ln_lo, MPFR_RNDU);
    } else {
        mpfr_div(q_lo, x, ln_lo, MPFR_RNDD);
        mpfr_div(q_hi, x, ln_hi, MPFR_RNDU);
    }

    /*
     * Test values are deliberately bounded, so the reference
     * quotient must fit in a signed long.
     */
    if (!mpfr_fits_slong_p(q_lo, MPFR_RNDN) ||
        !mpfr_fits_slong_p(q_hi, MPFR_RNDN))
        goto cleanup;

    kl = mpfr_get_si(q_lo, MPFR_RNDN);
    kh = mpfr_get_si(q_hi, MPFR_RNDN);

    if (kl != kh)
        goto cleanup;

    *k = kl;

    if (kl > 0) {
        mpfr_mul_si(prod_lo, ln_lo, kl, MPFR_RNDD);
        mpfr_mul_si(prod_hi, ln_hi, kl, MPFR_RNDU);
    } else if (kl < 0) {
        mpfr_mul_si(prod_lo, ln_hi, kl, MPFR_RNDD);
        mpfr_mul_si(prod_hi, ln_lo, kl, MPFR_RNDU);
    } else {
        mpfr_set_zero(prod_lo, 1);
        mpfr_set_zero(prod_hi, 1);
    }

    mpfr_sub(rem_lo, x, prod_hi, MPFR_RNDD);
    mpfr_sub(rem_hi, x, prod_lo, MPFR_RNDU);

    ok = 1;

cleanup:
    mpfr_clears(
        prod_hi, prod_lo,
        q_hi, q_lo,
        ln_hi, ln_lo,
        (mpfr_ptr)0
    );

    return ok ? 0 : -1;
}

static void check_case(
    const char *input,
    pbf_prec_t precision,
    const char *description)
{
    pbf_t x, rlo, rhi;
    mpfr_t exact, ref_lo, ref_hi;
    mpfr_t actual_lo, actual_hi;
    long expected_k = 0;
    long actual_k = LONG_MIN;
    int rc;

    pbf_init2(x, INPUT_PREC);
    pbf_init2(rlo, precision);
    pbf_init2(rhi, precision);

    mpfr_inits2(
        REF_PREC,
        exact, ref_lo, ref_hi,
        actual_lo, actual_hi,
        (mpfr_ptr)0
    );

    ++checks;

    if (pbf_set_str(x, input, 10, PBF_RNDN) != 0 ||
        pbf_to_mpfr_exact(exact, x) != 0) {
        fprintf(stderr, "FAIL: input construction: %s\n", description);
        ++failures;
        goto cleanup;
    }

    if (mpfr_reduce_reference(
            exact, &expected_k, ref_lo, ref_hi) != 0) {
        fprintf(stderr,
                "FAIL: MPFR reference could not certify k: %s\n",
                description);
        ++failures;
        goto cleanup;
    }

    rc = pbf_exp2_reduce(
        &actual_k, rlo, rhi, x, precision
    );

    if (rc != 0) {
        fprintf(stderr,
                "FAIL: reducer returned %d: %s precision=%ld\n",
                rc, description, (long)precision);
        ++failures;
        goto cleanup;
    }

    if (actual_k != expected_k) {
        fprintf(stderr,
                "FAIL: k mismatch: %s expected=%ld actual=%ld\n",
                description, expected_k, actual_k);
        ++failures;
    }

    if (pbf_cmp(rlo, rhi) > 0) {
        fprintf(stderr,
                "FAIL: reversed remainder interval: %s\n",
                description);
        ++failures;
        goto cleanup;
    }

    if (pbf_to_mpfr_exact(actual_lo, rlo) != 0 ||
        pbf_to_mpfr_exact(actual_hi, rhi) != 0) {
        fprintf(stderr,
                "FAIL: endpoint conversion: %s\n",
                description);
        ++failures;
        goto cleanup;
    }

    /*
     * Strong enclosure check:
     *
     * actual_lo <= reference remainder lower bound
     * actual_hi >= reference remainder upper bound
     *
     * The MPFR reference interval itself encloses the exact
     * mathematical remainder.
     */
    if (mpfr_cmp(actual_lo, ref_lo) > 0 ||
        mpfr_cmp(actual_hi, ref_hi) < 0) {
        fprintf(stderr,
                "FAIL: remainder enclosure: %s precision=%ld\n",
                description, (long)precision);

        mpfr_printf("  actual lower: %.50Re\n", actual_lo);
        mpfr_printf("  ref lower:    %.50Re\n", ref_lo);
        mpfr_printf("  ref upper:    %.50Re\n", ref_hi);
        mpfr_printf("  actual upper: %.50Re\n", actual_hi);

        ++failures;
    }

cleanup:
    mpfr_clears(
        actual_hi, actual_lo,
        ref_hi, ref_lo, exact,
        (mpfr_ptr)0
    );

    pbf_clear(rhi);
    pbf_clear(rlo);
    pbf_clear(x);
}

/*
 * Generate inputs close to (n + 1/2)*ln(2).
 * The small displacement tests both sides of the nearest-integer
 * decision boundary. Values are converted to decimal with enough
 * digits to preserve the displacement when loaded into PBF.
 */
static void check_half_integer_boundaries(void)
{
    mpfr_t x, ln2, half, delta, nvalue;
    char text[1200];

    mpfr_inits2(
        REF_PREC,
        x, ln2, half, delta, nvalue,
        (mpfr_ptr)0
    );

    mpfr_const_log2(ln2, MPFR_RNDN);
    mpfr_set_ui(half, 1, MPFR_RNDN);
    mpfr_div_2ui(half, half, 1, MPFR_RNDN);
    mpfr_set_ui(delta, 1, MPFR_RNDN);
    mpfr_mul_2si(delta, delta, -300, MPFR_RNDN);

    for (long n = -12; n <= 12; ++n) {
        mpfr_set_si(nvalue, n, MPFR_RNDN);
        mpfr_add(nvalue, nvalue, half, MPFR_RNDN);
        mpfr_mul(x, nvalue, ln2, MPFR_RNDN);

        for (int sign = -1; sign <= 1; sign += 2) {
            mpfr_t candidate;
            mpfr_init2(candidate, REF_PREC);

            if (sign < 0)
                mpfr_sub(candidate, x, delta, MPFR_RNDN);
            else
                mpfr_add(candidate, x, delta, MPFR_RNDN);

            mpfr_snprintf(text, sizeof(text), "%.700Rg", candidate);

            char description[128];
            snprintf(description, sizeof(description),
                     "half-boundary n=%ld displacement=%+d",
                     n, sign);

            check_case(text, 128, description);
            check_case(text, 512, description);

            mpfr_clear(candidate);
        }
    }

    mpfr_clears(
        nvalue, delta, half, ln2, x,
        (mpfr_ptr)0
    );
}

static void check_zero_and_signs(void)
{
    static const char *inputs[] = {
        "0",
        "0.0000000000000000000000000000000000001",
        "-0.0000000000000000000000000000000000001",
        "0.125",
        "-0.125",
        "0.346573590279972654708616060729088284",
        "-0.346573590279972654708616060729088284",
        "0.693147180559945309417232121458176568",
        "-0.693147180559945309417232121458176568",
        "1",
        "-1",
        "10",
        "-10",
        "50",
        "-50",
        "100",
        "-100"
    };

    static const pbf_prec_t precisions[] = {
        1, 2, 3, 24, 53, 128, 256, 512
    };

    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        for (size_t j = 0;
             j < sizeof(precisions) / sizeof(precisions[0]); ++j) {
            char description[128];

            snprintf(description, sizeof(description),
                     "input=%s precision=%ld",
                     inputs[i], (long)precisions[j]);

            check_case(inputs[i], precisions[j], description);
        }
    }
}

static void check_invalid_and_alias_cases(void)
{
    pbf_t x, lo, hi;
    long k = 12345;
    int rc;

    pbf_init2(x, 128);
    pbf_init2(lo, 128);
    pbf_init2(hi, 128);

    pbf_set_str(x, "1.25", 10, PBF_RNDN);
    pbf_set_ui(lo, 17, PBF_RNDN);
    pbf_set_ui(hi, 19, PBF_RNDN);

    rc = pbf_exp2_reduce(&k, lo, hi, x, 127);
    CHECK("reject mismatched work precision", rc == -1 && k == 12345);

    rc = pbf_exp2_reduce(&k, lo, hi, x, 128);
    CHECK("valid reduction", rc == 0);

    k = 12345;
    rc = pbf_exp2_reduce(&k, x, hi, x, 128);
    CHECK("reject rlo == x", rc == -1 && k == 12345);

    k = 12345;
    rc = pbf_exp2_reduce(&k, lo, x, x, 128);
    CHECK("reject rhi == x", rc == -1 && k == 12345);

    k = 12345;
    rc = pbf_exp2_reduce(&k, lo, lo, x, 128);
    CHECK("reject identical endpoints", rc == -1 && k == 12345);

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(x);
}

int main(void)
{
    check_zero_and_signs();
    check_half_integer_boundaries();
    check_invalid_and_alias_cases();

    printf("pbf_exp2_reduce checks: %lu\n", checks);
    printf("Failures: %lu\n", failures);

    return failures ? 1 : 0;
}

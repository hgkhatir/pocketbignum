#include <gmp.h>
#include <mpfr.h>
#include <stdio.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define WORK_PREC 384
#define REF_PREC  2048
#define TERMS     150

/*
 * hassan: Independent lower bound for atanh(s).
 *
 * A_N(s) = sum(j=0..N-1) s^(2j+1)/(2j+1)
 *
 * All operations round downward. The input s must be
 * nonnegative and no greater than the exact target.
 */
static void atanh_series_lower(
    pbf_ptr out, pbf_srcptr s, unsigned long terms)
{
    pbf_t s2, power, next, denominator, term, sum, tmp;

    pbf_init2(s2, WORK_PREC);
    pbf_init2(power, WORK_PREC);
    pbf_init2(next, WORK_PREC);
    pbf_init2(denominator, WORK_PREC);
    pbf_init2(term, WORK_PREC);
    pbf_init2(sum, WORK_PREC);
    pbf_init2(tmp, WORK_PREC);

    pbf_mul(s2, s, s, PBF_RNDD);
    pbf_set(power, s, PBF_RNDD);
    pbf_set_ui(sum, 0, PBF_RNDD);

    for (unsigned long j = 0; j < terms; ++j) {
        pbf_set_ui(denominator, 2 * j + 1, PBF_RNDD);
        pbf_div(term, power, denominator, PBF_RNDD);
        pbf_add(tmp, sum, term, PBF_RNDD);
        pbf_set(sum, tmp, PBF_RNDD);

        pbf_mul(next, power, s2, PBF_RNDD);
        pbf_set(power, next, PBF_RNDD);
    }

    pbf_set(out, sum, PBF_RNDD);

    pbf_clear(s2);
    pbf_clear(power);
    pbf_clear(next);
    pbf_clear(denominator);
    pbf_clear(term);
    pbf_clear(sum);
    pbf_clear(tmp);
}

/*
 * hassan: Independent upper bound for atanh(s).
 *
 * Uses:
 *   atanh(s) <= A_N(s) + 9*s^(2N+1)/(8*(2N+1))
 *
 * This follows from s <= 1/3 and
 *   1/(1-s^2) <= 9/8.
 *
 * All operations round upward.
 */
static void atanh_series_upper(
    pbf_ptr out, pbf_srcptr s, unsigned long terms)
{
    pbf_t s2, power, next, denominator;
    pbf_t term, sum, tmp, tail, nine, eight;

    pbf_init2(s2, WORK_PREC);
    pbf_init2(power, WORK_PREC);
    pbf_init2(next, WORK_PREC);
    pbf_init2(denominator, WORK_PREC);
    pbf_init2(term, WORK_PREC);
    pbf_init2(sum, WORK_PREC);
    pbf_init2(tmp, WORK_PREC);
    pbf_init2(tail, WORK_PREC);
    pbf_init2(nine, WORK_PREC);
    pbf_init2(eight, WORK_PREC);

    pbf_mul(s2, s, s, PBF_RNDU);
    pbf_set(power, s, PBF_RNDU);
    pbf_set_ui(sum, 0, PBF_RNDU);

    for (unsigned long j = 0; j < terms; ++j) {
        pbf_set_ui(denominator, 2 * j + 1, PBF_RNDU);
        pbf_div(term, power, denominator, PBF_RNDU);
        pbf_add(tmp, sum, term, PBF_RNDU);
        pbf_set(sum, tmp, PBF_RNDU);

        pbf_mul(next, power, s2, PBF_RNDU);
        pbf_set(power, next, PBF_RNDU);
    }

    /* power is now an upper bound for s^(2N+1). */
    pbf_set_ui(denominator, 2 * terms + 1, PBF_RNDU);
    pbf_div(tail, power, denominator, PBF_RNDU);

    pbf_set_ui(nine, 9, PBF_RNDU);
    pbf_set_ui(eight, 8, PBF_RNDU);

    pbf_mul(tmp, tail, nine, PBF_RNDU);
    pbf_div(tail, tmp, eight, PBF_RNDU);

    pbf_add(out, sum, tail, PBF_RNDU);

    pbf_clear(s2);
    pbf_clear(power);
    pbf_clear(next);
    pbf_clear(denominator);
    pbf_clear(term);
    pbf_clear(sum);
    pbf_clear(tmp);
    pbf_clear(tail);
    pbf_clear(nine);
    pbf_clear(eight);
}

int main(void)
{
    int failures = 0;

    pbf_t one, three, slo, shi, lower, upper;
    mpfr_t ref_lo, ref_hi, lo, hi;

    pbf_init2(one, WORK_PREC);
    pbf_init2(three, WORK_PREC);
    pbf_init2(slo, WORK_PREC);
    pbf_init2(shi, WORK_PREC);
    pbf_init2(lower, WORK_PREC);
    pbf_init2(upper, WORK_PREC);

    mpfr_init2(ref_lo, REF_PREC);
    mpfr_init2(ref_hi, REF_PREC);
    mpfr_init2(lo, REF_PREC);
    mpfr_init2(hi, REF_PREC);

    pbf_set_ui(one, 1, PBF_RNDN);
    pbf_set_ui(three, 3, PBF_RNDN);

    /* Outward-rounded interval enclosing exact 1/3. */
    pbf_div(slo, one, three, PBF_RNDD);
    pbf_div(shi, one, three, PBF_RNDU);

    atanh_series_lower(lower, slo, TERMS);
    atanh_series_upper(upper, shi, TERMS);


    {
        long e;
        char *str_lo = pbf_get_str(
            NULL, &e, 2, WORK_PREC, lower, PBF_RNDN);
        if (!str_lo) {
            fprintf(stderr, "Cannot convert lower bound\n");
            failures++;
            goto cleanup;
        }

        mpfr_set_str(lo, str_lo, 2, MPFR_RNDN);
        mpfr_mul_2si(lo, lo, e - (long)strlen(str_lo), MPFR_RNDN);
        pbf_free_str(str_lo);

        char *str_hi = pbf_get_str(
            NULL, &e, 2, WORK_PREC, upper, PBF_RNDN);
        if (!str_hi) {
            fprintf(stderr, "Cannot convert upper bound\n");
            failures++;
            goto cleanup;
        }

        mpfr_set_str(hi, str_hi, 2, MPFR_RNDN);
        mpfr_mul_2si(hi, hi, e - (long)strlen(str_hi), MPFR_RNDN);
        pbf_free_str(str_hi);
    }

    /*
     * Directed MPFR reference bounds for atanh(1/3).
     * The exact argument is represented by MPFR at 2048 bits.
     */
    mpfr_set_ui(ref_lo, 1, MPFR_RNDN);
    mpfr_div_ui(ref_lo, ref_lo, 3, MPFR_RNDD);

    mpfr_set_ui(ref_hi, 1, MPFR_RNDN);
    mpfr_div_ui(ref_hi, ref_hi, 3, MPFR_RNDU);

    mpfr_atanh(ref_lo, ref_lo, MPFR_RNDD);
    mpfr_atanh(ref_hi, ref_hi, MPFR_RNDU);

    printf("===== atanh series and remainder test =====\n");
    printf("Work precision: %d bits\n", WORK_PREC);
    printf("Series terms:   %d\n", TERMS);

    if (mpfr_cmp(lo, ref_lo) > 0) {
        fprintf(stderr, "FAIL: lower bound exceeds reference lower bound\n");
        failures++;
    }

    if (mpfr_cmp(hi, ref_hi) < 0) {
        fprintf(stderr, "FAIL: upper bound is below reference upper bound\n");
        failures++;
    }

    if (!failures) {
        printf("PASS: series lower bound and remainder upper bound\n");
    } else {
        mpfr_printf("lower:     %.40Re\n", lo);
        mpfr_printf("reference: %.40Re .. %.40Re\n", ref_lo, ref_hi);
        mpfr_printf("upper:     %.40Re\n", hi);
    }

cleanup:
    mpfr_clear(ref_lo);
    mpfr_clear(ref_hi);
    mpfr_clear(lo);
    mpfr_clear(hi);

    pbf_clear(one);
    pbf_clear(three);
    pbf_clear(slo);
    pbf_clear(shi);
    pbf_clear(lower);
    pbf_clear(upper);

    return failures ? 1 : 0;
}

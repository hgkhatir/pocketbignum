#include <gmp.h>
#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define INPUT_PREC 320
#define WORK_PREC  1024
#define REF_PREC   2048
#define TERMS      400

static unsigned long attempts;
static unsigned long failures;

static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);
    if (!digits) return -1;

    size_t n = strlen(digits);
    size_t ndigits = n - (digits[0] == '-' ? 1 : 0);
    long shift = (long)e - (long)ndigits;

    char *input = malloc(n + 48);
    if (!input) {
        mpfr_free_str(digits);
        return -1;
    }

    snprintf(input, n + 48, "%sp%ld", digits, shift);
    int rc = pbf_set_str(dst, input, 2, PBF_RNDN);

    free(input);
    mpfr_free_str(digits);
    return rc;
}

static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    long e;
    char *digits = pbf_get_str(
        NULL, &e, 2, pbf_get_prec(src), src, PBF_RNDN
    );
    if (!digits) return -1;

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
 * hassan: Independent lower bound for atanh(s).
 *
 * A_N(s) = sum(j=0..N-1) s^(2j+1)/(2j+1)
 *
 * All operations round downward.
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
 * R_N <= 9*s^(2N+1)/(8*(2N+1)), for 0 <= s <= 1/3.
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

    /* power >= s^(2N+1). */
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


/* hassan: Independent final-rounding certification against MPFR. */
static int check_log_rounding(mpfr_srcptr exact_x,
                              pbf_srcptr log_lo,
                              pbf_srcptr log_hi,
                              const char *category)
{
    static const pbf_prec_t precisions[] = {
        1, 2, 53, 128, 256, 512
    };

    static const pbf_rnd_t pbf_modes[] = {
        PBF_RNDN,
        PBF_RNDZ,
        PBF_RNDU,
        PBF_RNDD,
        PBF_RNDA
    };

    static const mpfr_rnd_t mpfr_modes[] = {
        MPFR_RNDN,
        MPFR_RNDZ,
        MPFR_RNDU,
        MPFR_RNDD,
        MPFR_RNDA
    };

    static const char *mode_names[] = {
        "RNDN", "RNDZ", "RNDU", "RNDD", "RNDA"
    };

    int local_failures = 0;

    pbf_t rounded_lo, rounded_hi;
    mpfr_t reference, candidate;

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]);
         pi++) {

        pbf_init2(rounded_lo, precisions[pi]);
        pbf_init2(rounded_hi, precisions[pi]);

        mpfr_init2(reference, precisions[pi]);
        mpfr_init2(candidate, REF_PREC);

        for (size_t ri = 0;
             ri < sizeof(pbf_modes) / sizeof(pbf_modes[0]);
             ri++) {

            /*
             * Round both interval endpoints independently.
             */
            pbf_set(rounded_lo, log_lo, pbf_modes[ri]);
            pbf_set(rounded_hi, log_hi, pbf_modes[ri]);

            /*
             * If the rounded endpoints differ, the interval
             * does not yet certify the final rounded value.
             */
            if (pbf_cmp(rounded_lo, rounded_hi) != 0) {
                fprintf(stderr,
                        "FAIL rounding value: %s, precision=%ld, mode=%s\n",
                        category, precisions[pi], mode_names[ri]);

                local_failures++;
                continue;
            }

            /*
             * Independent correctly-rounded MPFR reference.
             * The return value is MPFR's ternary result.
             */
            int mpfr_ternary =
                mpfr_log(reference, exact_x, mpfr_modes[ri]);

            /*
             * Convert the PBF candidate exactly to MPFR.
             */
            if (pbf_to_mpfr(candidate, rounded_lo) != 0) {
                fprintf(stderr,
                        "FAIL candidate conversion: %s, precision=%ld, mode=%s\n",
                        category, precisions[pi], mode_names[ri]);

                local_failures++;
                continue;
            }

            /*
             * Compare the rounded values.
             */
            if (mpfr_cmp(candidate, reference) != 0) {
                fprintf(stderr,
                        "FAIL rounded value vs MPFR: %s, precision=%ld, mode=%s\n",
                        category, precisions[pi], mode_names[ri]);

                local_failures++;
                continue;
            }

            /*
             * Certify the ternary result from the interval.
             *
             * Positive: rounded candidate is above exact log.
             * Negative: rounded candidate is below exact log.
             */
            int lo_cmp = pbf_cmp(log_lo, rounded_lo);
            int hi_cmp = pbf_cmp(log_hi, rounded_lo);

            int certified_ternary;

            if (hi_cmp < 0) {
                certified_ternary = 1;
            } else if (lo_cmp > 0) {
                certified_ternary = -1;
            } else if (lo_cmp == 0 && hi_cmp == 0) {
                certified_ternary = 0;
            } else {
                fprintf(stderr,
                        "FAIL ternary not certified: %s, precision=%ld, mode=%s\n",
                        category, precisions[pi], mode_names[ri]);

                local_failures++;
                continue;
            }

            int expected_ternary =
                (mpfr_ternary > 0) - (mpfr_ternary < 0);

            if (certified_ternary != expected_ternary) {
                fprintf(stderr,
                        "FAIL ternary mismatch: %s, precision=%ld, mode=%s"
                        " (PBF=%d, MPFR=%d)\n",
                        category, precisions[pi], mode_names[ri],
                        certified_ternary, expected_ternary);

                local_failures++;
            }
        }

        mpfr_clear(reference);
        mpfr_clear(candidate);

        pbf_clear(rounded_lo);
        pbf_clear(rounded_hi);
    }

    return local_failures;
}



static void check_case(mpfr_srcptr input, const char *category)
{
    attempts++;

    pbf_t x, m, one, numerator, denominator, slo, shi;


    mpfr_t exact_x, reference, lo, hi;
    mpfr_t m_ref, num_ref, den_ref;
    mpfr_t s_ref_lo, s_ref_hi;
    mpfr_t atanh_ref_lo, atanh_ref_hi;


    pbf_t atanh_lo, atanh_hi;

    /* hassan: Logarithm interval construction. */
    pbf_t two, three, third_lo, third_hi;
    pbf_t ln2_atanh_lo, ln2_atanh_hi;
    pbf_t ln2_lo, ln2_hi;
    pbf_t kabs, product_lo, product_hi;
    pbf_t kln2_lo, kln2_hi;
    pbf_t twice_atanh_lo, twice_atanh_hi;
    pbf_t log_lo, log_hi;


    pbf_init2(x, INPUT_PREC);
    pbf_init2(m, WORK_PREC);
    pbf_init2(one, WORK_PREC);
    pbf_init2(numerator, WORK_PREC);
    pbf_init2(denominator, WORK_PREC);
    pbf_init2(slo, WORK_PREC);
    pbf_init2(shi, WORK_PREC);
    pbf_init2(atanh_lo, WORK_PREC);
    pbf_init2(atanh_hi, WORK_PREC);

    mpfr_init2(exact_x, REF_PREC);
    mpfr_init2(reference, REF_PREC);
    mpfr_init2(lo, REF_PREC);
    mpfr_init2(hi, REF_PREC);

    mpfr_init2(m_ref, REF_PREC);
    mpfr_init2(num_ref, REF_PREC);
    mpfr_init2(den_ref, REF_PREC);
    mpfr_init2(s_ref_lo, REF_PREC);
    mpfr_init2(s_ref_hi, REF_PREC);
    mpfr_init2(atanh_ref_lo, REF_PREC);
    mpfr_init2(atanh_ref_hi, REF_PREC);

    mpfr_t log_ref_lo, log_ref_hi;
    mpfr_init2(log_ref_lo, REF_PREC);
    mpfr_init2(log_ref_hi, REF_PREC);


    pbf_init2(two, WORK_PREC);
    pbf_init2(three, WORK_PREC);
    pbf_init2(third_lo, WORK_PREC);
    pbf_init2(third_hi, WORK_PREC);

    pbf_init2(ln2_atanh_lo, WORK_PREC);
    pbf_init2(ln2_atanh_hi, WORK_PREC);
    pbf_init2(ln2_lo, WORK_PREC);
    pbf_init2(ln2_hi, WORK_PREC);

    pbf_init2(kabs, WORK_PREC);
    pbf_init2(product_lo, WORK_PREC);
    pbf_init2(product_hi, WORK_PREC);
    pbf_init2(kln2_lo, WORK_PREC);
    pbf_init2(kln2_hi, WORK_PREC);

    pbf_init2(twice_atanh_lo, WORK_PREC);
    pbf_init2(twice_atanh_hi, WORK_PREC);
    pbf_init2(log_lo, WORK_PREC);
    pbf_init2(log_hi, WORK_PREC);



    if (mpfr_to_pbf(x, input) != 0 ||
        pbf_to_mpfr(exact_x, x) != 0 ||
        !mpfr_equal_p(exact_x, input)) {
        fprintf(stderr, "Input conversion failure: %s\n", category);
        failures++;
        goto cleanup;
    }

    pbf_view v = pbf_view_of(x);
    if (v.cls != PBF_C_NUM || v.sign <= 0) {
        fprintf(stderr, "Unexpected input class: %s\n", category);
        failures++;
        goto cleanup;
    }

    /*
     * hassan: Exact normalization.
     *
     * x = m * 2^k, 1 <= m < 2
     * m = M * 2^(1-L), where L is the significand bit length.
     */
    long L = pbn_bitlen_n(v.mp, v.mn);
    v.e = 1 - L;
    v.ex = 1;

    if (pbf_set_v(m, v, PBF_RNDN, 0) != 0) {
        fprintf(stderr, "Normalization failed: %s\n", category);
        failures++;
        goto cleanup;
    }

    pbf_set_ui(one, 1, PBF_RNDN);

    /* Exact numerator and denominator at WORK_PREC. */
    pbf_add_v(numerator,
              pbf_view_of(m),
              pbf_view_neg(pbf_view_of(one)),
              PBF_RNDN, 0);

    pbf_add_v(denominator,
              pbf_view_of(m),
              pbf_view_of(one),
              PBF_RNDN, 0);

    /* Outward-rounded interval for s = (m-1)/(m+1). */
    pbf_div_v(slo,
              pbf_view_of(numerator),
              pbf_view_of(denominator),
              PBF_RNDD, 0);

    pbf_div_v(shi,
              pbf_view_of(numerator),
              pbf_view_of(denominator),
              PBF_RNDU, 0);

    /*
     * hassan: Independent outward-rounded atanh interval.
     */
    atanh_series_lower(atanh_lo, slo, TERMS);
    atanh_series_upper(atanh_hi, shi, TERMS);

    /*
     * Independent MPFR reference for normalized m.
     * The power-of-two scaling is exact at REF_PREC.
     */
    mpfr_exp_t ex = mpfr_get_exp(exact_x);
    mpfr_mul_2si(m_ref, exact_x, 1 - ex, MPFR_RNDN);

    /* Original independent reference for s. */
    mpfr_set(reference, m_ref, MPFR_RNDN);
    mpfr_sub_ui(reference, reference, 1, MPFR_RNDN);
    mpfr_add_ui(den_ref, reference, 2, MPFR_RNDN);
    mpfr_div(reference, reference, den_ref, MPFR_RNDN);

    if (pbf_to_mpfr(lo, slo) != 0 ||
        pbf_to_mpfr(hi, shi) != 0) {
        fprintf(stderr, "s endpoint conversion failure: %s\n", category);
        failures++;
        goto cleanup;
    }

    if (mpfr_cmp(lo, reference) > 0 ||
        mpfr_cmp(reference, hi) > 0) {
        failures++;
        fprintf(stderr, "FAIL s interval: %s\n", category);
        mpfr_printf("  reference: %.30Re\n", reference);
        mpfr_printf("  lower:     %.30Re\n", lo);
        mpfr_printf("  upper:     %.30Re\n", hi);
    }

    /*
     * hassan: Directed MPFR reference for exact s.
     *
     * m_ref is exact because it is a power-of-two scaling
     * of the exactly represented input.
     */
    mpfr_sub_ui(num_ref, m_ref, 1, MPFR_RNDN);
    mpfr_add_ui(den_ref, m_ref, 1, MPFR_RNDN);

    mpfr_div(s_ref_lo, num_ref, den_ref, MPFR_RNDD);
    mpfr_div(s_ref_hi, num_ref, den_ref, MPFR_RNDU);

    mpfr_atanh(atanh_ref_lo, s_ref_lo, MPFR_RNDD);
    mpfr_atanh(atanh_ref_hi, s_ref_hi, MPFR_RNDU);

    /*
     * Convert PBF atanh endpoints to MPFR.
     */
    if (pbf_to_mpfr(lo, atanh_lo) != 0 ||
        pbf_to_mpfr(hi, atanh_hi) != 0) {
        fprintf(stderr, "atanh endpoint conversion failure: %s\n",
                category);
        failures++;
        goto cleanup;
    }

    /*
     * Check:
     *   atanh_lo <= atanh(s) <= atanh_hi
     */
    if (mpfr_cmp(lo, atanh_ref_lo) > 0 ||
        mpfr_cmp(hi, atanh_ref_hi) < 0) {
        failures++;
        fprintf(stderr, "FAIL atanh interval: %s\n", category);
        mpfr_printf("  lower:     %.30Re\n", lo);
        mpfr_printf("  reference: %.30Re .. %.30Re\n",
                    atanh_ref_lo, atanh_ref_hi);
        mpfr_printf("  upper:     %.30Re\n", hi);
    }

    /*
     * hassan: Independent logarithm interval construction.
     *
     * ln(x) = 2*atanh(s) + k*ln(2)
     *
     * ln(2) = 2*atanh(1/3)
     */

    /* Construct outward-rounded 1/3. */
    pbf_set_ui(two, 1, PBF_RNDN);
    pbf_set_ui(three, 3, PBF_RNDN);

    pbf_div(third_lo, two, three, PBF_RNDD);
    pbf_div(third_hi, two, three, PBF_RNDU);

    /* Construct an interval for atanh(1/3). */
    atanh_series_lower(ln2_atanh_lo, third_lo, TERMS);
    atanh_series_upper(ln2_atanh_hi, third_hi, TERMS);

    /* ln(2) = 2*atanh(1/3). */
    pbf_mul_ui(ln2_lo, ln2_atanh_lo, 2, PBF_RNDD);
    pbf_mul_ui(ln2_hi, ln2_atanh_hi, 2, PBF_RNDU);

    /* Multiply the ln(2) interval by |k|. */
    long k = (long)mpfr_get_exp(exact_x) - 1;
    unsigned long abs_k = (unsigned long)(k < 0 ? -k : k);

    pbf_set_ui(kabs, abs_k, PBF_RNDN);

    if (k >= 0) {
        pbf_mul(product_lo, ln2_lo, kabs, PBF_RNDD);
        pbf_mul(product_hi, ln2_hi, kabs, PBF_RNDU);

        pbf_set(kln2_lo, product_lo, PBF_RNDD);
        pbf_set(kln2_hi, product_hi, PBF_RNDU);
    } else {
        /*
         * Negative multiplication reverses interval endpoints:
         *
         * k*ln2 = -|k|*ln2
         */
        pbf_mul(product_lo, ln2_hi, kabs, PBF_RNDU);
        pbf_mul(product_hi, ln2_lo, kabs, PBF_RNDD);

        pbf_neg(kln2_lo, product_lo, PBF_RNDD);
        pbf_neg(kln2_hi, product_hi, PBF_RNDU);
    }

    /* Calculate 2*atanh(s), preserving outward rounding. */
    pbf_mul_ui(twice_atanh_lo, atanh_lo, 2, PBF_RNDD);
    pbf_mul_ui(twice_atanh_hi, atanh_hi, 2, PBF_RNDU);

    /* Combine the two intervals. */
    pbf_add(log_lo, twice_atanh_lo, kln2_lo, PBF_RNDD);
    pbf_add(log_hi, twice_atanh_hi, kln2_hi, PBF_RNDU);

    /* Convert the final interval to MPFR. */
    if (pbf_to_mpfr(lo, log_lo) != 0 ||
        pbf_to_mpfr(hi, log_hi) != 0) {
        fprintf(stderr, "Log interval conversion failure: %s\n", category);
        failures++;
        goto cleanup;
    }

    /* Independent directed MPFR reference for ln(x). */
    mpfr_log(log_ref_lo, exact_x, MPFR_RNDD);
    mpfr_log(log_ref_hi, exact_x, MPFR_RNDU);

    /* Verify containment. */
    if (mpfr_cmp(lo, log_ref_lo) > 0 ||
        mpfr_cmp(hi, log_ref_hi) < 0) {
        failures++;

        fprintf(stderr, "FAIL logarithm interval: %s (k=%ld)\n",
                category, k);

        mpfr_printf("  lower:     %.40Re\n", lo);
        mpfr_printf("  reference: %.40Re .. %.40Re\n",
                    log_ref_lo, log_ref_hi);
        mpfr_printf("  upper:     %.40Re\n", hi);
    }

    /*
     * hassan: Verify final rounding at multiple precisions
     * and all supported rounding modes.
     */
    failures += check_log_rounding(exact_x,
                                   log_lo,
                                   log_hi,
                                   category);

cleanup:
    mpfr_clear(exact_x);
    mpfr_clear(reference);
    mpfr_clear(lo);
    mpfr_clear(hi);

    mpfr_clear(m_ref);
    mpfr_clear(num_ref);
    mpfr_clear(den_ref);
    mpfr_clear(s_ref_lo);
    mpfr_clear(s_ref_hi);
    mpfr_clear(atanh_ref_lo);
    mpfr_clear(atanh_ref_hi);

    pbf_clear(x);
    pbf_clear(m);
    pbf_clear(one);
    pbf_clear(numerator);
    pbf_clear(denominator);
    pbf_clear(slo);
    pbf_clear(shi);
    pbf_clear(atanh_lo);
    pbf_clear(atanh_hi);

    mpfr_clear(log_ref_lo);
    mpfr_clear(log_ref_hi);

    pbf_clear(two);
    pbf_clear(three);
    pbf_clear(third_lo);
    pbf_clear(third_hi);

    pbf_clear(ln2_atanh_lo);
    pbf_clear(ln2_atanh_hi);
    pbf_clear(ln2_lo);
    pbf_clear(ln2_hi);

    pbf_clear(kabs);
    pbf_clear(product_lo);
    pbf_clear(product_hi);
    pbf_clear(kln2_lo);
    pbf_clear(kln2_hi);

    pbf_clear(twice_atanh_lo);
    pbf_clear(twice_atanh_hi);
    pbf_clear(log_lo);
    pbf_clear(log_hi);

}


static void test_near_one(void)
{
    mpfr_t x, delta;
    mpfr_init2(x, INPUT_PREC);
    mpfr_init2(delta, INPUT_PREC);

    for (long k = 1; k < INPUT_PREC; ++k) {
        mpfr_set_ui(x, 1, MPFR_RNDN);
        mpfr_set_ui_2exp(delta, 1, -k, MPFR_RNDN);
        mpfr_add(x, x, delta, MPFR_RNDN);
        check_case(x, "near-one-above");

        mpfr_set_ui(x, 1, MPFR_RNDN);
        mpfr_sub(x, x, delta, MPFR_RNDN);
        check_case(x, "near-one-below");
    }

    mpfr_clear(x);
    mpfr_clear(delta);
}

static void test_powers_of_two(void)
{
    mpfr_t x;
    mpfr_init2(x, INPUT_PREC);

    for (long e = -1000; e <= 1000; e += 25) {
        mpfr_set_ui_2exp(x, 1, e, MPFR_RNDN);
        check_case(x, "power-of-two");

        mpfr_nextbelow(x);
        check_case(x, "power-two-below");

        mpfr_set_ui_2exp(x, 1, e, MPFR_RNDN);
        mpfr_nextabove(x);
        check_case(x, "power-two-above");
    }

    mpfr_clear(x);
}

int main(void)
{
    printf("===== Normalization and s-interval test =====\n");
    printf("Input precision: %d bits\n", INPUT_PREC);
    printf("Work precision:  %d bits\n", WORK_PREC);
    printf("Reference:       %d bits\n\n", REF_PREC);

    test_near_one();
    test_powers_of_two();

    printf("\n===== SUMMARY =====\n");
    printf("Attempts: %lu\n", attempts);
    printf("Failures: %lu\n", failures);

    return failures ? 1 : 0;
}

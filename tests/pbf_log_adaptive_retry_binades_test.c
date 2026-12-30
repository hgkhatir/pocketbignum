#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <limits.h>
#include <mpfr.h>

#define REF_PREC 8192

/* Reuse the independently tested interval implementation and helpers. */
#define main pbf_log_combined_interval_original_main
#include "pbf_log_combined_interval_test.c"
#undef main

#define MAX_WORK_PREC 8192
#define MAX_RETRIES   12



typedef struct {
    pbf_rnd_t pbf;
    mpfr_rnd_t mpfr;
    const char *name;
} rounding_case;

static const rounding_case rounding_modes[] = {
    { PBF_RNDN, MPFR_RNDN, "RNDN" },
    { PBF_RNDZ, MPFR_RNDZ, "RNDZ" },
    { PBF_RNDU, MPFR_RNDU, "RNDU" },
    { PBF_RNDD, MPFR_RNDD, "RNDD" },
    { PBF_RNDA, MPFR_RNDA, "RNDA" }
};

static unsigned long adaptive_attempts;
static unsigned long adaptive_certified;
static unsigned long adaptive_uncertified;
static unsigned long adaptive_failures;
static unsigned long adaptive_retries;

/*
 * hassan: Test-only adaptive logarithm interval construction.
 *
 * The interval is rebuilt at each working precision. No approximation
 * or non-directed rounding is used in the interval construction.
 */
static int build_log_interval(
    pbf_ptr loglo,
    pbf_ptr loghi,
    pbf_srcptr x,
    pbf_prec_t terms
)
{
    pbf_prec_t wp = pbf_get_prec(loglo);

    pbf_t slo, shi, atanhlo, atanhhi;
    pbf_t ln2lo, ln2hi, kln2lo, kln2hi;

    pbn_limb kbuf[2];
    pbf_view xv, kv;
    long k;
    uint64_t kabs;

    int rc = -1;

    if (pbf_get_prec(loghi) != wp || wp < pbf_get_prec(x))
        return -1;

    pbf_init2(slo, wp);
    pbf_init2(shi, wp);
    pbf_init2(atanhlo, wp);
    pbf_init2(atanhhi, wp);
    pbf_init2(ln2lo, wp);
    pbf_init2(ln2hi, wp);
    pbf_init2(kln2lo, wp);
    pbf_init2(kln2hi, wp);

    if (pbf_log_normalized_s_interval(slo, shi, x) != 0)
        goto cleanup;

    if (pbf_log_atanh_endpoint(atanhlo, slo, terms, 0) != 0 ||
        pbf_log_atanh_endpoint(atanhhi, shi, terms, 1) != 0)
        goto cleanup;

    if (make_ln2_interval(ln2lo, ln2hi, terms) != 0)
        goto cleanup;

    xv = pbf_view_of(x);
    k = xv.ex - 1;

    kabs = k < 0
        ? (uint64_t)(-(k + 1)) + UINT64_C(1)
        : (uint64_t)k;

    kv = pbf_view_u64(kabs, k < 0 ? -1 : 1, kbuf);

    if (k >= 0) {
        pbf_mul_v(
            kln2lo, pbf_view_of(ln2lo), kv, PBF_RNDD, 0
        );
        pbf_mul_v(
            kln2hi, pbf_view_of(ln2hi), kv, PBF_RNDU, 0
        );
    } else {
        pbf_mul_v(
            kln2lo, pbf_view_of(ln2hi), kv, PBF_RNDD, 0
        );
        pbf_mul_v(
            kln2hi, pbf_view_of(ln2lo), kv, PBF_RNDU, 0
        );
    }

    pbf_add_v(
        loglo,
        pbf_view_of(atanhlo),
        pbf_view_of(kln2lo),
        PBF_RNDD,
        0
    );

    pbf_add_v(
        loghi,
        pbf_view_of(atanhhi),
        pbf_view_of(kln2hi),
        PBF_RNDU,
        0
    );

    rc = 0;

cleanup:
    pbf_clear(slo);
    pbf_clear(shi);
    pbf_clear(atanhlo);
    pbf_clear(atanhhi);
    pbf_clear(ln2lo);
    pbf_clear(ln2hi);
    pbf_clear(kln2lo);
    pbf_clear(kln2hi);

    return rc;
}

/*
 * hassan: Test-only adaptive correct-rounding certification.
 *
 * Certification requires:
 *   1. Both interval endpoints round to the same destination value.
 *   2. Both endpoint roundings have the same ternary result.
 *
 * The accepted value and ternary are then checked against MPFR.
 */
static void check_adaptive_case(
    mpfr_srcptr input,
    pbf_prec_t input_prec,
    pbf_prec_t dst_prec,
    const rounding_case *mode,
    const char *label
)
{
    pbf_t x, rounded_lo, rounded_hi;

    mpfr_t exactx, reference, actual, actual_hi;

    pbf_prec_t initial_wp;
    pbf_prec_t wp;
    int certified = 0;
    int accepted_ternary = 0;
    int reference_ternary = 0;
    int retry;

    pbf_init2(x, input_prec);
    pbf_init2(rounded_lo, dst_prec);
    pbf_init2(rounded_hi, dst_prec);

    mpfr_init2(exactx, REF_PREC);
    mpfr_init2(reference, dst_prec);
    mpfr_init2(actual, REF_PREC);
    mpfr_init2(actual_hi, REF_PREC);

    int rc_in = mpfr_to_pbf(x, input);
    int rc_out = rc_in == 0 ? pbf_to_mpfr(exactx, x) : -999;
    int equal = rc_out == 0 ? mpfr_equal_p(exactx, input) : 0;

    if (rc_in != 0 || rc_out != 0 || !equal) {
        printf("INPUT CONVERSION FAILURE: %s\n", label);
        printf("  mpfr_to_pbf rc = %d\n", rc_in);
        printf("  pbf_to_mpfr rc = %d\n", rc_out);
        printf("  equal          = %d\n", equal);
        printf("  MPFR input     = ");
        mpfr_printf("%.100Rg\n", input);
        if (rc_out == 0) {
            printf("  PBF roundtrip  = ");
            mpfr_printf("%.100Rg\n", exactx);
        }

        printf("  input precision = %ld\n", mpfr_get_prec(input));
        printf("  PBF precision   = %ld\n", pbf_get_prec(x));
        printf("  roundtrip prec  = %ld\n", mpfr_get_prec(exactx));
        printf("  input bits      = %ld\n", mpfr_get_exp(input));
        printf("  roundtrip bits  = %ld\n", mpfr_get_exp(exactx));
        printf("  difference      = ");
        mpfr_t diff;
        mpfr_init2(diff, REF_PREC);
        mpfr_sub(diff, input, exactx, MPFR_RNDN);
        mpfr_printf("%.30Re\n", diff);
        mpfr_clear(diff);

        adaptive_failures++;
        goto cleanup;
    }

    /*
     * hassan: Retry-path experiment.
     * Start at the exact input precision, while preserving
     * build_log_interval()'s requirement wp >= prec(x).
     * This intentionally starts below destination precision.
     */
    initial_wp = input_prec;

    wp = initial_wp;

    adaptive_attempts++;

    for (retry = 0; retry < MAX_RETRIES && wp <= MAX_WORK_PREC; ++retry) {
        pbf_t loglo, loghi;
        int tern_lo, tern_hi;
        int same_value, same_ternary;

        pbf_init2(loglo, wp);
        pbf_init2(loghi, wp);

        /*
         * The term count grows with work precision.
         * The series tail decreases geometrically for s <= 1/3.
         */
        pbf_prec_t terms = (wp + 2) / 3;

        if (build_log_interval(loglo, loghi, x, terms) != 0) {
            printf("INTERVAL BUILD FAILURE: %s, wp=%ld\n", label, wp);
            adaptive_failures++;
            pbf_clear(loglo);
            pbf_clear(loghi);
            goto cleanup;
        }

        tern_lo = pbf_set(rounded_lo, loglo, mode->pbf);
        tern_hi = pbf_set(rounded_hi, loghi, mode->pbf);

        same_value = (pbf_cmp(rounded_lo, rounded_hi) == 0);
        same_ternary = (tern_lo == tern_hi);

        if (same_value && same_ternary) {
            certified = 1;
            accepted_ternary = tern_lo;
            pbf_clear(loglo);
            pbf_clear(loghi);
            break;
        }

        pbf_clear(loglo);
        pbf_clear(loghi);

        adaptive_retries++;

        /*
         * Increase precision geometrically, with a minimum increment.
         * Check arithmetic before increasing.
         */
        pbf_prec_t increment = wp / 2;
        if (increment < 64)
            increment = 64;

        if (wp > MAX_WORK_PREC - increment)
            break;

        wp += increment;
    }

    if (!certified) {
        adaptive_uncertified++;
        printf(
            "UNCERTIFIED: %s, mode=%s, initial=%ld final=%ld\n",
            label, mode->name, initial_wp, wp
        );
        goto cleanup;
    }

    adaptive_certified++;

    reference_ternary = mpfr_log(reference, exactx, mode->mpfr);

    if (pbf_to_mpfr(actual, rounded_lo) != 0) {
        printf("RESULT CONVERSION FAILURE: %s\n", label);
        adaptive_failures++;
        goto cleanup;
    }

    if (!mpfr_equal_p(actual, reference)) {
        pbf_to_mpfr(actual_hi, rounded_hi);

        printf("\n===== VALUE MISMATCH DETAILS =====\n");
        printf("Label:       %s\n", label);
        printf("Mode:        %s\n", mode->name);
        printf("Input prec:  %ld\n", input_prec);
        printf("Output prec: %ld\n", dst_prec);
        printf("Work prec:   %ld\n", wp);
        printf("Input:       ");
        mpfr_printf("%.80Rg\n", exactx);
        printf("PBF lower:   ");
        mpfr_printf("%.80Rg\n", actual);
        printf("PBF upper:   ");
        mpfr_printf("%.80Rg\n", actual_hi);
        printf("MPFR result: ");
        mpfr_printf("%.80Rg\n", reference);
        printf("PBF ternary: %d\n", accepted_ternary);
        printf("MPFR ternary:%d\n", reference_ternary);
        printf("=================================\n");

        adaptive_failures++;
        exit(2);
    }

    if (accepted_ternary != reference_ternary) {
        printf(
            "TERNARY MISMATCH: %s, mode=%s, wp=%ld "
            "(PBF=%d MPFR=%d)\n",
            label, mode->name, wp,
            accepted_ternary, reference_ternary
        );
        adaptive_failures++;
    }

cleanup:
    mpfr_clear(exactx);
    mpfr_clear(reference);
    mpfr_clear(actual);
    mpfr_clear(actual_hi);

    pbf_clear(x);
    pbf_clear(rounded_lo);
    pbf_clear(rounded_hi);
}

static void test_input(
    mpfr_srcptr input,
    pbf_prec_t input_prec,
    const char *label
)
{
    static const pbf_prec_t destination_precisions[] = {
        53, 128, 256, 320
    };

    for (size_t pi = 0;
         pi < sizeof(destination_precisions) /
              sizeof(destination_precisions[0]);
         ++pi) {

        for (size_t ri = 0;
             ri < sizeof(rounding_modes) /
                  sizeof(rounding_modes[0]);
             ++ri) {

            check_adaptive_case(
                input,
                input_prec,
                destination_precisions[pi],
                &rounding_modes[ri],
                label
            );
        }
    }
}


/* hassan: Measure the actual distance from log(input)
 * to the intended destination rounding midpoint.
 */
static void report_midpoint_distance(
    mpfr_srcptr input,
    mpfr_srcptr midpoint,
    pbf_prec_t dst_prec,
    const char *label
)
{
    mpfr_t actual_log, distance, half_ulp, ratio;

    mpfr_init2(actual_log, REF_PREC);
    mpfr_init2(distance, REF_PREC);
    mpfr_init2(half_ulp, REF_PREC);
    mpfr_init2(ratio, REF_PREC);

    mpfr_log(actual_log, input, MPFR_RNDN);
    mpfr_sub(distance, actual_log, midpoint, MPFR_RNDN);
    mpfr_abs(distance, distance, MPFR_RNDN);

    mpfr_set_ui(half_ulp, 1, MPFR_RNDN);
    mpfr_div_2ui(half_ulp, half_ulp,
                 (unsigned long)dst_prec, MPFR_RNDN);

    mpfr_div(ratio, distance, half_ulp, MPFR_RNDN);

    printf(
        "  midpoint distance [%s, p=%ld]: ",
        label, dst_prec
    );
    mpfr_printf("%.8Re", distance);

    printf("  (relative to half-ulp: ");
    mpfr_printf("%.8Re)\n", ratio);

    mpfr_clear(actual_log);
    mpfr_clear(distance);
    mpfr_clear(half_ulp);
    mpfr_clear(ratio);
}


/* hassan: Hard-to-round logarithm test.
 *
 * Generate inputs by exponentiating exact destination-precision
 * rounding midpoints, then round the inputs to controlled precisions.
 */

int main(void)
{
    static const pbf_prec_t destination_precisions[] = {
        320
    };

    static const pbf_prec_t input_precisions[] = {
        128, 256, 512, 1024
    };

    static const long midpoint_exponents[] = {
        -10, -1, 0, 1, 10
    };

    mpfr_t midpoint, delta, input;

    mpfr_init2(midpoint, REF_PREC);
    mpfr_init2(delta, REF_PREC);

    printf("===== Adaptive retry-path binade test =====\n");

    for (size_t pi = 0;
         pi < sizeof(destination_precisions) /
              sizeof(destination_precisions[0]);
         ++pi) {

        pbf_prec_t dst_prec = destination_precisions[pi];

        for (size_t mi = 0;
             mi < sizeof(midpoint_exponents) /
                  sizeof(midpoint_exponents[0]);
             ++mi) {

            long midpoint_exp = midpoint_exponents[mi];

            /*
             * Midpoint between 2^e and its next p-bit successor:
             *
             * midpoint = 2^e + 2^(e-p)
             */
            mpfr_set_ui(midpoint, 1, MPFR_RNDN);
            mpfr_mul_2si(midpoint, midpoint, midpoint_exp, MPFR_RNDN);

            mpfr_set_ui(delta, 1, MPFR_RNDN);
            mpfr_mul_2si(
                delta, delta,
                midpoint_exp - (long)dst_prec,
                MPFR_RNDN
            );

            mpfr_add(midpoint, midpoint, delta, MPFR_RNDN);

            for (int sign = 0; sign < 2; ++sign) {

                if (sign)
                    mpfr_neg(midpoint, midpoint, MPFR_RNDN);

                for (size_t qi = 0;
                     qi < sizeof(input_precisions) /
                          sizeof(input_precisions[0]);
                     ++qi) {

                    pbf_prec_t input_prec = input_precisions[qi];

                    mpfr_init2(input, input_prec);

                    mpfr_exp(input, midpoint, MPFR_RNDN);

                    printf(
                        "Testing dst=%ld input=%ld midpoint_exp=%ld midpoint_sign=%s\n",
                        dst_prec,
                        input_prec,
                        midpoint_exp,
                        sign ? "negative" : "positive"
                    );

                    report_midpoint_distance(
                        input, midpoint, dst_prec,
                        sign ? "negative" : "positive"
                    );

                    for (size_t ri = 0;
                         ri < sizeof(rounding_modes) /
                              sizeof(rounding_modes[0]);
                         ++ri) {

                        check_adaptive_case(
                            input,
                            input_prec,
                            dst_prec,
                            &rounding_modes[ri],
                            sign ? "negative-rounding-midpoint"
                                 : "positive-rounding-midpoint"
                        );
                    }

                    mpfr_clear(input);
                }

                if (sign)
                    mpfr_neg(midpoint, midpoint, MPFR_RNDN);
            }
        }
    }

    mpfr_clear(midpoint);
    mpfr_clear(delta);

    printf("\n===== SUMMARY =====\n");
    printf("Attempts:       %lu\n", adaptive_attempts);
    printf("Certified:      %lu\n", adaptive_certified);
    printf("Uncertified:    %lu\n", adaptive_uncertified);
    printf("Retries:        %lu\n", adaptive_retries);
    printf("Failures:       %lu\n", adaptive_failures);

    return (adaptive_failures || adaptive_uncertified) ? 1 : 0;
}

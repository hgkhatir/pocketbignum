#include <gmp.h>
#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#ifndef REF_PREC
#define REF_PREC 1600
#endif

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
 * hassan: Construct an outward-rounded interval for ln(2).
 *
 * ln(2) = 2*atanh(1/3).
 *
 * Since 1/3 is not exactly representable in binary:
 *   - evaluate the series at tlo <= 1/3;
 *   - correct the upper endpoint using the derivative bound
 *
 *     atanh(1/3) - atanh(tlo) <= (9/8)*(1/3 - tlo).
 *
 * The upper correction uses thi >= 1/3, so thi-tlo
 * safely bounds the exact difference.
 */
static int make_ln2_interval(
    pbf_ptr ln2lo,
    pbf_ptr ln2hi,
    pbf_prec_t terms
)
{
    pbf_prec_t p = pbf_get_prec(ln2lo);

    pbf_t one, three, tlo, thi;
    pbf_t alo, ahi, gap, correction, tmp;
    pbn_limb dbuf[2];
    pbf_view v;

    if (pbf_get_prec(ln2hi) != p)
        return -1;

    pbf_init2(one, p);
    pbf_init2(three, p);
    pbf_init2(tlo, p);
    pbf_init2(thi, p);
    pbf_init2(alo, p);
    pbf_init2(ahi, p);
    pbf_init2(gap, p);
    pbf_init2(correction, p);
    pbf_init2(tmp, p);

    pbf_set_ui(one, 1, PBF_RNDN);
    pbf_set_ui(three, 3, PBF_RNDN);

    pbf_div(tlo, one, three, PBF_RNDD);
    pbf_div(thi, one, three, PBF_RNDU);

    if (pbf_log_atanh_endpoint(alo, tlo, terms, 0) != 0 ||
        pbf_log_atanh_endpoint(ahi, tlo, terms, 1) != 0)
        goto error;

    /* Lower endpoint: 2*atanh(tlo). */
    pbf_set(ln2lo, alo, PBF_RNDD);

    /* gap >= 1/3 - tlo. */
    pbf_sub(gap, thi, tlo, PBF_RNDU);

    /*
     * correction >= 2*(9/8)*gap = 9*gap/4.
     */
    pbf_mul_ui(tmp, gap, 9, PBF_RNDU);
    pbf_div_ui(correction, tmp, 4, PBF_RNDU);

    pbf_add(ln2hi, ahi, correction, PBF_RNDU);

    pbf_clear(one);
    pbf_clear(three);
    pbf_clear(tlo);
    pbf_clear(thi);
    pbf_clear(alo);
    pbf_clear(ahi);
    pbf_clear(gap);
    pbf_clear(correction);
    pbf_clear(tmp);

    (void)dbuf;
    (void)v;
    return 0;

error:
    pbf_clear(one);
    pbf_clear(three);
    pbf_clear(tlo);
    pbf_clear(thi);
    pbf_clear(alo);
    pbf_clear(ahi);
    pbf_clear(gap);
    pbf_clear(correction);
    pbf_clear(tmp);
    return -1;
}

/*
 * hassan: Build and verify the complete logarithm interval.
 *
 * x = m*2^k
 * ln(x) = 2*atanh(s) + k*ln(2)
 */
static void check_case(
    mpfr_srcptr input,
    pbf_prec_t input_prec,
    pbf_prec_t work_prec,
    const char *label
)
{
    pbf_t x, slo, shi;
    pbf_t atanhlo, atanhhi;
    pbf_t ln2lo, ln2hi;
    pbf_t kln2lo, kln2hi;
    pbf_t loglo, loghi;

    mpfr_t exactx, reference, gotlo, gothi;

    pbf_init2(x, input_prec);
    pbf_init2(slo, work_prec);
    pbf_init2(shi, work_prec);
    pbf_init2(atanhlo, work_prec);
    pbf_init2(atanhhi, work_prec);
    pbf_init2(ln2lo, work_prec);
    pbf_init2(ln2hi, work_prec);
    pbf_init2(kln2lo, work_prec);
    pbf_init2(kln2hi, work_prec);
    pbf_init2(loglo, work_prec);
    pbf_init2(loghi, work_prec);

    mpfr_init2(exactx, REF_PREC);
    mpfr_init2(reference, REF_PREC);
    mpfr_init2(gotlo, REF_PREC);
    mpfr_init2(gothi, REF_PREC);

    if (mpfr_to_pbf(x, input) != 0 ||
        pbf_to_mpfr(exactx, x) != 0 ||
        !mpfr_equal_p(exactx, input)) {
        printf("INPUT CONVERSION FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    if (pbf_log_normalized_s_interval(slo, shi, x) != 0) {
        printf("NORMALIZATION FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    pbf_prec_t terms = (work_prec + 2) / 3;

    if (pbf_log_atanh_endpoint(atanhlo, slo, terms, 0) != 0 ||
        pbf_log_atanh_endpoint(atanhhi, shi, terms, 1) != 0) {
        printf("ATANH FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    if (make_ln2_interval(ln2lo, ln2hi, terms) != 0) {
        printf("LN2 INTERVAL FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    /*
     * k = exponent(x) - 1.
     * pbf_get_exp() returns the normalized binary exponent.
     */
    /* x = m * 2^k, where 1 <= m < 2. */
    pbf_view xv = pbf_view_of(x);
    long k = xv.ex - 1;
    uint64_t kabs = k < 0
        ? (uint64_t)(-(k + 1)) + 1
        : (uint64_t)k;

    pbn_limb kbuf[2];
    pbf_view kv = pbf_view_u64(kabs, k < 0 ? -1 : 1, kbuf);

    if (k >= 0) {
        pbf_mul_v(
            kln2lo, pbf_view_of(ln2lo), kv, PBF_RNDD, 0
        );
        pbf_mul_v(
            kln2hi, pbf_view_of(ln2hi), kv, PBF_RNDU, 0
        );
    } else {
        /* Negative multiplier reverses the endpoints. */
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

    if (pbf_to_mpfr(gotlo, loglo) != 0 ||
        pbf_to_mpfr(gothi, loghi) != 0) {
        printf("OUTPUT CONVERSION FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    mpfr_log(reference, exactx, MPFR_RNDN);

    attempts++;

    if (mpfr_cmp(gotlo, reference) > 0) {
        printf("LOWER LOG BOUND FAILURE: %s (k=%ld)\n", label, k);
        failures++;
    }

    if (mpfr_cmp(gothi, reference) < 0) {
        printf("UPPER LOG BOUND FAILURE: %s (k=%ld)\n", label, k);
        failures++;
    }

    if (mpfr_cmp(gotlo, gothi) > 0) {
        printf("INTERVAL ORDER FAILURE: %s\n", label);
        failures++;
    }

cleanup:
    mpfr_clear(exactx);
    mpfr_clear(reference);
    mpfr_clear(gotlo);
    mpfr_clear(gothi);

    pbf_clear(x);
    pbf_clear(slo);
    pbf_clear(shi);
    pbf_clear(atanhlo);
    pbf_clear(atanhhi);
    pbf_clear(ln2lo);
    pbf_clear(ln2hi);
    pbf_clear(kln2lo);
    pbf_clear(kln2hi);
    pbf_clear(loglo);
    pbf_clear(loghi);
}

int main(void)
{
    static const pbf_prec_t input_precisions[] = {
        128, 256, 320, 512
    };

    static const pbf_prec_t work_extras[] = {
        64, 128, 256
    };

    static const unsigned fractions[] = {
        0, 1, 2, 3, 7, 15, 255, 65535
    };

    static const long exponents[] = {
        -500, -100, -1, 0, 1, 100, 500
    };

    mpfr_t input, fraction;
    mpfr_init2(input, REF_PREC);
    mpfr_init2(fraction, REF_PREC);

    printf("===== Combined logarithm interval test =====\n");

    for (size_t pi = 0;
         pi < sizeof(input_precisions) / sizeof(input_precisions[0]);
         ++pi) {

        pbf_prec_t ip = input_precisions[pi];

        for (size_t fi = 0;
             fi < sizeof(fractions) / sizeof(fractions[0]);
             ++fi) {

            for (size_t ei = 0;
                 ei < sizeof(exponents) / sizeof(exponents[0]);
                 ++ei) {

                /*
                 * m = 1 + fraction/2^20.
                 * Exercise exact powers of two and values above them.
                 */
                mpfr_set_ui(input, 1, MPFR_RNDN);
                mpfr_set_ui(fraction, fractions[fi], MPFR_RNDN);
                mpfr_div_2ui(fraction, fraction, 20, MPFR_RNDN);
                mpfr_add(input, input, fraction, MPFR_RNDN);
                mpfr_mul_2si(input, input, exponents[ei], MPFR_RNDN);

                for (size_t wi = 0;
                     wi < sizeof(work_extras) / sizeof(work_extras[0]);
                     ++wi) {

                    pbf_prec_t wp = ip + work_extras[wi];
                    char label[160];

                    snprintf(
                        label, sizeof(label),
                        "prec=%ld work=%ld fraction=%u exponent=%ld",
                        ip, wp, fractions[fi], exponents[ei]
                    );

                    check_case(input, ip, wp, label);
                }
            }
        }
    }

    /*
     * Near-one and near-two values.
     */
    for (unsigned i = 1; i <= 256; ++i) {
        mpfr_set_ui(input, 1, MPFR_RNDN);
        mpfr_set_ui(fraction, 1, MPFR_RNDN);
        mpfr_div_2ui(fraction, fraction, i, MPFR_RNDN);
        mpfr_add(input, input, fraction, MPFR_RNDN);

        check_case(input, 320, 448, "near-one-above");

        mpfr_set_ui(input, 2, MPFR_RNDN);
        mpfr_sub(input, input, fraction, MPFR_RNDN);

        check_case(input, 320, 448, "near-two-below");
    }

    mpfr_clear(input);
    mpfr_clear(fraction);

    printf("\n===== SUMMARY =====\n");
    printf("Attempts: %lu\n", attempts);
    printf("Failures: %lu\n", failures);

    return failures ? 1 : 0;
}

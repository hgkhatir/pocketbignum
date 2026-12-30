#include <gmp.h>
#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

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

static void check_case(
    mpfr_srcptr input,
    pbf_prec_t input_prec,
    pbf_prec_t work_prec,
    const char *label
)
{
    pbf_t x, slo, shi;
    mpfr_t exact_x, m, reference, lo, hi, third;

    pbf_init2(x, input_prec);
    pbf_init2(slo, work_prec);
    pbf_init2(shi, work_prec);

    mpfr_init2(exact_x, 1400);
    mpfr_init2(m, 1400);
    mpfr_init2(reference, 1400);
    mpfr_init2(lo, 1400);
    mpfr_init2(hi, 1400);
    mpfr_init2(third, 1400);

    if (mpfr_to_pbf(x, input) != 0 ||
        pbf_to_mpfr(exact_x, x) != 0 ||
        !mpfr_equal_p(exact_x, input)) {
        printf("INPUT CONVERSION FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    if (pbf_log_normalized_s_interval(slo, shi, x) != 0) {
        printf("HELPER FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    /*
     * Independent MPFR normalization of the exact PBF input.
     *
     * m = x * 2^(1-exponent(x))
     * s = (m-1)/(m+1)
     */
    mpfr_exp_t ex = mpfr_get_exp(exact_x);
    mpfr_mul_2si(m, exact_x, 1 - ex, MPFR_RNDN);

    mpfr_sub_ui(reference, m, 1, MPFR_RNDN);
    mpfr_add_ui(lo, m, 1, MPFR_RNDN);
    mpfr_div(reference, reference, lo, MPFR_RNDN);

    if (pbf_to_mpfr(lo, slo) != 0 ||
        pbf_to_mpfr(hi, shi) != 0) {
        printf("OUTPUT CONVERSION FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    attempts++;

    if (mpfr_cmp(lo, reference) > 0) {
        printf("LOWER BOUND FAILURE: %s\n", label);
        failures++;
    }

    if (mpfr_cmp(hi, reference) < 0) {
        printf("UPPER BOUND FAILURE: %s\n", label);
        failures++;
    }

    if (mpfr_cmp(lo, hi) > 0) {
        printf("INTERVAL ORDER FAILURE: %s\n", label);
        failures++;
    }

    mpfr_set_ui(third, 1, MPFR_RNDN);
    mpfr_div_ui(third, third, 3, MPFR_RNDN);

    mpfr_set_zero(reference, 1);

    if (mpfr_cmp(lo, reference) < 0) {
        printf("NEGATIVE LOWER ENDPOINT: %s\n", label);
        failures++;
    }

    if (mpfr_cmp(hi, third) > 0) {
        printf("UPPER ENDPOINT EXCEEDS 1/3: %s\n", label);
        failures++;
    }

cleanup:
    mpfr_clear(exact_x);
    mpfr_clear(m);
    mpfr_clear(reference);
    mpfr_clear(lo);
    mpfr_clear(hi);
    mpfr_clear(third);

    pbf_clear(x);
    pbf_clear(slo);
    pbf_clear(shi);
}

int main(void)
{
    static const pbf_prec_t input_precisions[] = {
        128, 256, 320, 512
    };

    static const pbf_prec_t work_extras[] = {
        32, 64, 128
    };

    static const uint64_t fractions[] = {
        0,
        1,
        2,
        3,
        UINT64_C(0x7fffffffffffffff),
        UINT64_C(0xfffffffffffffffe),
        UINT64_MAX
    };

    static const long exponents[] = {
        -500, -1, 0, 1, 500
    };

    mpfr_t input, fraction;
    mpfr_init2(input, 1400);
    mpfr_init2(fraction, 1400);

    printf("===== Normalized s interval test =====\n");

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
                 * m = 1 + fraction / 2^64
                 * x = m * 2^exponent
                 */
                mpfr_set_ui(input, 1, MPFR_RNDN);
                mpfr_set_ui(
                    fraction,
                    (unsigned long)(fractions[fi] >> 32),
                    MPFR_RNDN
                );
                mpfr_mul_2ui(fraction, fraction, 32, MPFR_RNDN);

                mpfr_t low32;
                mpfr_init2(low32, 1400);
                mpfr_set_ui(low32, (unsigned long)(fractions[fi] & UINT64_C(0xffffffff)),
                            MPFR_RNDN);
                mpfr_add(fraction, fraction, low32, MPFR_RNDN);
                mpfr_clear(low32);
                mpfr_div_2ui(fraction, fraction, 64, MPFR_RNDN);
                mpfr_add(input, input, fraction, MPFR_RNDN);
                mpfr_mul_2si(
                    input, input, exponents[ei], MPFR_RNDN
                );

                for (size_t wi = 0;
                     wi < sizeof(work_extras) / sizeof(work_extras[0]);
                     ++wi) {

                    pbf_prec_t wp = ip + work_extras[wi];
                    char label[160];

                    snprintf(
                        label, sizeof(label),
                        "input=%ld work=%ld fraction=%llu exponent=%ld",
                        ip, wp,
                        (unsigned long long)fractions[fi],
                        exponents[ei]
                    );

                    check_case(input, ip, wp, label);
                }
            }
        }
    }

    /*
     * Additional values immediately below 2, using a 256-bit
     * significand, and immediately above 1.
     */
    for (int i = 1; i <= 256; ++i) {
        mpfr_set_ui(input, 2, MPFR_RNDN);
        mpfr_set_ui(fraction, 1, MPFR_RNDN);
        mpfr_div_2ui(fraction, fraction, (unsigned)i, MPFR_RNDN);
        mpfr_sub(input, input, fraction, MPFR_RNDN);

        check_case(input, 320, 384, "near-two-below");
    }

    for (int i = 1; i <= 256; ++i) {
        mpfr_set_ui(input, 1, MPFR_RNDN);
        mpfr_set_ui(fraction, 1, MPFR_RNDN);
        mpfr_div_2ui(fraction, fraction, (unsigned)i, MPFR_RNDN);
        mpfr_add(input, input, fraction, MPFR_RNDN);

        check_case(input, 320, 384, "near-one-above");
    }

    mpfr_clear(input);
    mpfr_clear(fraction);

    printf("\n===== SUMMARY =====\n");
    printf("Attempts: %lu\n", attempts);
    printf("Failures: %lu\n", failures);

    return failures ? 1 : 0;
}

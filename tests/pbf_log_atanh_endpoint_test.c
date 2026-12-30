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

static int mpfr_to_pbf_down(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDD);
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
    int rc = pbf_set_str(dst, input, 2, PBF_RNDD);

    free(input);
    mpfr_free_str(digits);
    return rc;
}

static void check_endpoint(
    pbf_prec_t precision,
    unsigned long terms,
    mpfr_srcptr source,
    const char *label,
    int negative
)
{
    pbf_t s, lo, hi;
    mpfr_t exact_s, reference, got_lo, got_hi;
    int rc1, rc2;

    pbf_init2(s, precision);
    pbf_init2(lo, precision);
    pbf_init2(hi, precision);

    mpfr_init2(exact_s, precision + 64);
    mpfr_init2(reference, precision + 256);
    mpfr_init2(got_lo, precision + 256);
    mpfr_init2(got_hi, precision + 256);

    if (mpfr_to_pbf_down(s, source) != 0) {
        printf("CONVERSION FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    if (negative)
        pbf_neg(s, s, PBF_RNDN);

    if (pbf_to_mpfr(exact_s, s) != 0) {
        printf("CONVERSION FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    mpfr_atanh(reference, exact_s, MPFR_RNDN);
    mpfr_mul_2ui(reference, reference, 1, MPFR_RNDN);

    rc1 = pbf_log_atanh_endpoint(lo, s, (pbf_prec_t)terms, 0);
    rc2 = pbf_log_atanh_endpoint(hi, s, (pbf_prec_t)terms, 1);

    if (rc1 != 0 || rc2 != 0 ||
        pbf_to_mpfr(got_lo, lo) != 0 ||
        pbf_to_mpfr(got_hi, hi) != 0) {
        printf("HELPER FAILURE: %s\n", label);
        failures++;
        goto cleanup;
    }

    attempts++;

    if (mpfr_cmp(got_lo, reference) > 0) {
        printf("LOWER BOUND FAILURE: %s\n", label);
        failures++;
    }

    if (mpfr_cmp(got_hi, reference) < 0) {
        printf("UPPER BOUND FAILURE: %s\n", label);
        failures++;
    }

    if (mpfr_cmp(got_lo, got_hi) > 0) {
        printf("INTERVAL ORDER FAILURE: %s\n", label);
        failures++;
    }

cleanup:
    mpfr_clear(exact_s);
    mpfr_clear(reference);
    mpfr_clear(got_lo);
    mpfr_clear(got_hi);

    pbf_clear(s);
    pbf_clear(lo);
    pbf_clear(hi);
}




static void check_contract(void)
{
    pbf_t s, lo, hi;
    int rc;

    pbf_init2(s, 128);
    pbf_init2(lo, 128);
    pbf_init2(hi, 128);

    printf("\n===== Endpoint contract tests =====\n");

    /* Zero is accepted and produces positive zero. */
    pbf_set_zero(s, 1);
    rc = pbf_log_atanh_endpoint(lo, s, 10, 0);
    attempts++;
    if (rc != 0 || pbf_sgn(lo) != 0) {
        printf("FAIL: positive zero input\n");
        failures++;
    }

    /* Negative zero is also accepted and produces positive zero. */
    pbf_set_zero(s, -1);
    rc = pbf_log_atanh_endpoint(lo, s, 10, 1);
    attempts++;
    if (rc != 0 || pbf_sgn(lo) != 0) {
        printf("FAIL: negative zero input\n");
        failures++;
    }

    /* NaN must be rejected. */
    pbf_set_nan(s);
    rc = pbf_log_atanh_endpoint(lo, s, 10, 0);
    attempts++;
    if (rc == 0) {
        printf("FAIL: NaN input accepted\n");
        failures++;
    }

    /* Positive infinity must be rejected. */
    pbf_set_inf(s, 1);
    rc = pbf_log_atanh_endpoint(lo, s, 10, 0);
    attempts++;
    if (rc == 0) {
        printf("FAIL: positive infinity accepted\n");
        failures++;
    }

    /* Negative infinity must be rejected. */
    pbf_set_inf(s, -1);
    rc = pbf_log_atanh_endpoint(lo, s, 10, 0);
    attempts++;
    if (rc == 0) {
        printf("FAIL: negative infinity accepted\n");
        failures++;
    }

    /* |s| > 1/3 must be rejected. */
    pbf_set_ui(s, 1, PBF_RNDN);
    pbf_div_ui(s, s, 2, PBF_RNDN);
    rc = pbf_log_atanh_endpoint(lo, s, 10, 0);
    attempts++;
    if (rc == 0) {
        printf("FAIL: s=1/2 accepted\n");
        failures++;
    }

    /* Invalid term count must be rejected. */
    pbf_set_ui(s, 1, PBF_RNDN);
    pbf_div_ui(s, s, 4, PBF_RNDN);
    rc = pbf_log_atanh_endpoint(lo, s, 0, 0);
    attempts++;
    if (rc == 0) {
        printf("FAIL: zero terms accepted\n");
        failures++;
    }

    /* Invalid upper flag must be rejected. */
    rc = pbf_log_atanh_endpoint(lo, s, 10, 2);
    attempts++;
    if (rc == 0) {
        printf("FAIL: invalid upper flag accepted\n");
        failures++;
    }

    /* Precision mismatch must be rejected. */
    pbf_t mismatched;
    pbf_init2(mismatched, 256);
    pbf_set_ui(mismatched, 1, PBF_RNDN);
    pbf_div_ui(mismatched, mismatched, 4, PBF_RNDN);

    rc = pbf_log_atanh_endpoint(lo, mismatched, 10, 0);
    attempts++;
    if (rc == 0) {
        printf("FAIL: precision mismatch accepted\n");
        failures++;
    }

    pbf_clear(mismatched);
    pbf_clear(s);
    pbf_clear(lo);
    pbf_clear(hi);
}

static void check_exact_aliasing(void)
{
    const pbf_prec_t precision = 256;
    const unsigned long terms = 100;

    pbf_t xlo, xhi;
    mpfr_t exact_s, reference, got_lo, got_hi;

    int rc_lo, rc_hi;

    pbf_init2(xlo, precision);
    pbf_init2(xhi, precision);

    mpfr_init2(exact_s, precision + 64);
    mpfr_init2(reference, precision + 256);
    mpfr_init2(got_lo, precision + 256);
    mpfr_init2(got_hi, precision + 256);

    printf("\n===== Exact aliasing tests =====\n");

    for (int negative = 0; negative <= 1; ++negative) {

        /* Prepare identical inputs: s = +1/4 or s = -1/4. */
        pbf_set_ui(xlo, 1, PBF_RNDN);
        pbf_div_ui(xlo, xlo, 4, PBF_RNDN);

        pbf_set_ui(xhi, 1, PBF_RNDN);
        pbf_div_ui(xhi, xhi, 4, PBF_RNDN);

        if (negative) {
            pbf_neg(xlo, xlo, PBF_RNDN);
            pbf_neg(xhi, xhi, PBF_RNDN);
        }

        /* Save the exact input before either object is overwritten. */
        if (pbf_to_mpfr(exact_s, xlo) != 0) {
            printf("ALIAS CONVERSION FAILURE: negative=%d\n",
                   negative);
            failures++;
            continue;
        }

        mpfr_atanh(reference, exact_s, MPFR_RNDN);
        mpfr_mul_2ui(reference, reference, 1, MPFR_RNDN);

        /*
         * Exact alias: output and input are the same object.
         * Lower endpoint.
         */
        rc_lo = pbf_log_atanh_endpoint(
            xlo, xlo, (pbf_prec_t)terms, 0
        );

        attempts++;

        if (rc_lo != 0 || pbf_to_mpfr(got_lo, xlo) != 0) {
            printf("LOWER ALIAS FAILURE: negative=%d\n",
                   negative);
            failures++;
        } else if (mpfr_cmp(got_lo, reference) > 0) {
            printf("LOWER ALIAS BOUND FAILURE: negative=%d\n",
                   negative);
            failures++;
        }

        /*
         * Exact alias: output and input are the same object.
         * Upper endpoint.
         */
        rc_hi = pbf_log_atanh_endpoint(
            xhi, xhi, (pbf_prec_t)terms, 1
        );

        attempts++;

        if (rc_hi != 0 || pbf_to_mpfr(got_hi, xhi) != 0) {
            printf("UPPER ALIAS FAILURE: negative=%d\n",
                   negative);
            failures++;
        } else if (mpfr_cmp(got_hi, reference) < 0) {
            printf("UPPER ALIAS BOUND FAILURE: negative=%d\n",
                   negative);
            failures++;
        }

        if (rc_lo == 0 && rc_hi == 0 &&
            pbf_to_mpfr(got_lo, xlo) == 0 &&
            pbf_to_mpfr(got_hi, xhi) == 0 &&
            mpfr_cmp(got_lo, got_hi) > 0) {
            printf("ALIAS INTERVAL ORDER FAILURE: negative=%d\n",
                   negative);
            failures++;
        }
    }

    mpfr_clear(got_hi);
    mpfr_clear(got_lo);
    mpfr_clear(reference);
    mpfr_clear(exact_s);

    pbf_clear(xhi);
    pbf_clear(xlo);
}


int main(void)
{
    static const pbf_prec_t precisions[] = {
        128, 256, 512, 1024
    };

    static const unsigned long denominators[] = {
        4, 8, 16, 32, 64
    };

    mpfr_t source;
    mpfr_init2(source, 1200);

    printf("===== Independent atanh endpoint test =====\n");

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]);
         ++pi) {

        pbf_prec_t w = precisions[pi];
        unsigned long terms = (unsigned long)((w + 2) / 3);


        /* Positive dyadic inputs. */
        for (size_t si = 0;
             si < sizeof(denominators) / sizeof(denominators[0]);
             ++si) {

            mpfr_set_ui(source, 1, MPFR_RNDN);
            mpfr_div_ui(
                source, source, denominators[si], MPFR_RNDN
            );

            char label[128];
            snprintf(label, sizeof(label),
                     "precision=%ld, s=1/%lu",
                     w, denominators[si]);

            check_endpoint(w, terms, source, label, 0);
        }

        /* Negative dyadic inputs. */
        for (size_t si = 0;
             si < sizeof(denominators) / sizeof(denominators[0]);
             ++si) {

            /* Keep source positive; check_endpoint() negates s. */
            mpfr_set_ui(source, 1, MPFR_RNDN);
            mpfr_div_ui(
                source, source, denominators[si], MPFR_RNDN
            );

            char label[128];
            snprintf(label, sizeof(label),
                     "precision=%ld, s=-1/%lu",
                     w, denominators[si]);

            check_endpoint(w, terms, source, label, 1);
        }

        /* Positive input immediately below 1/3. */
        mpfr_set_ui(source, 1, MPFR_RNDN);
        mpfr_div_ui(source, source, 3, MPFR_RNDD);

        {
            char label[128];
            snprintf(label, sizeof(label),
                     "precision=%ld, s=below-1/3", w);

            check_endpoint(w, terms, source, label, 0);
        }

        /* Negative input immediately above -1/3. */
        {
            char label[128];
            snprintf(label, sizeof(label),
                     "precision=%ld, s=above-negative-1/3", w);

            check_endpoint(w, terms, source, label, 1);
        }
    }
    check_contract();
    check_exact_aliasing();
    mpfr_clear(source);

    printf("\n===== SUMMARY =====\n");
    printf("Attempts: %lu\n", attempts);
    printf("Failures: %lu\n", failures);

    return failures ? 1 : 0;
}

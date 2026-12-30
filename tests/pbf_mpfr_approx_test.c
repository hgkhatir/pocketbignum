#include <gmp.h>
#include <mpfr.h>
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <stdio.h>

#include <stdlib.h>
#include <string.h>

/* Convert PBF to MPFR for reference comparisons. */
static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *digits = pbf_get_str(
        NULL, &e, 2,
        (size_t)pbf_get_prec(src),
        src, PBF_RNDN
    );

    if (!digits)
        return -1;

    int ret = mpfr_set_str(dst, digits, 2, MPFR_RNDN);

    if (ret == 0) {
        size_t n = strlen(digits);

        if (digits[0] == '-' || digits[0] == '+')
            n--;

        long shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(digits);
    return ret;
}

static int check_error_bound(
    const char *name,
    const char *input,
    pbf_t x,
    pbf_t result,
    long wp,
    long c,
    mpfr_ptr exact,
    mpfr_ptr approx,
    mpfr_ptr error,
    mpfr_ptr relative,
    mpfr_ptr bound)
{
    if (pbf_to_mpfr(approx, result) != 0) {
        printf("CONVERSION FAILURE: %s %s\n", name, input);
        return 1;
    }

    mpfr_sub(error, approx, exact, MPFR_RNDN);
    mpfr_abs(error, error, MPFR_RNDN);

    mpfr_abs(relative, exact, MPFR_RNDN);

    if (mpfr_zero_p(relative)) {
        printf("ZERO REFERENCE: %s %s\n", name, input);
        return 1;
    }

    mpfr_div(relative, error, relative, MPFR_RNDN);

    mpfr_set_ui(bound, 1, MPFR_RNDN);
    if (c - wp >= 0)
        mpfr_mul_2ui(bound, bound, (unsigned long)(c - wp), MPFR_RNDN);
    else
        mpfr_div_2ui(bound, bound, (unsigned long)(wp - c), MPFR_RNDN);

    int pass = mpfr_cmp(relative, bound) <= 0;

    printf("%s %s: %s  c=%ld  relative_error=%.5e  bound=%.5e\n",
           name, input, pass ? "PASS" : "FAIL", c,
           mpfr_get_d(relative, MPFR_RNDN),
           mpfr_get_d(bound, MPFR_RNDN));

    if (!pass) {
        mpfr_printf("    reference = %.20Re\\n", exact);
        mpfr_printf("    result    = %.20Re\\n", approx);
    }

    (void)x;
    return !pass;
}

int main(void)
{
    static const char *log_inputs[] = {
        "0.5",
        "0.7",
        "0.707106781186547524400844362104849039",
        "0.9",
        "0.999999",
        "1.000001",
        "1.0000000000000000000000000000000000001",
        "1.1",
        "1.414213562373095048801688724209698079",
        "2",
        "10",
        "1e-50",
        "1e50"
    };

    static const char *exp_inputs[] = {
        "-174.845",
        "-100",
        "-10",
        "-1",
        "-0.693147180559945309417232121458176568",
        "-0.1",
        "0",
        "0.1",
        "1",
        "10"
    };

    const long input_prec = 512;
    const long wp = 320;
    const long ref_prec = 2048;
    int failures = 0;
    size_t i;

    pbf_t x, result;
    mpfr_t mx, exact, approx, error, relative, bound;

    pbf_init2(x, input_prec);
    pbf_init2(result, wp);

    mpfr_init2(mx, ref_prec);
    mpfr_init2(exact, ref_prec);
    mpfr_init2(approx, ref_prec);
    mpfr_init2(error, ref_prec);
    mpfr_init2(relative, ref_prec);
    mpfr_init2(bound, ref_prec);

    printf("===== LOG APPROXIMATION =====\n");

    for (i = 0; i < sizeof(log_inputs) / sizeof(log_inputs[0]); ++i) {
        int pr = pbf_set_str(x, log_inputs[i], 10, PBF_RNDN);

        if (pr != 0 || pbf_to_mpfr(mx, x) != 0) {
            printf("INPUT FAILURE: log %s\n", log_inputs[i]);
            failures++;
            continue;
        }

        if (mpfr_cmp_ui(mx, 1) == 0) {
            printf("SKIP: log input rounded to exactly 1: %s\n",
                   log_inputs[i]);
            continue;
        }

        mpfr_log(exact, mx, MPFR_RNDN);

        long c = pbf_log_approx(result, pbf_view_of(x), wp);

        failures += check_error_bound(
            "log", log_inputs[i], x, result, wp, c,
            exact, approx, error, relative, bound);
    }

    printf("\n===== EXP APPROXIMATION =====\n");

    for (i = 0; i < sizeof(exp_inputs) / sizeof(exp_inputs[0]); ++i) {
        int pr = pbf_set_str(x, exp_inputs[i], 10, PBF_RNDN);

        if (pr != 0 || pbf_to_mpfr(mx, x) != 0) {
            printf("INPUT FAILURE: exp %s\n", exp_inputs[i]);
            failures++;
            continue;
        }

        mpfr_exp(exact, mx, MPFR_RNDN);

        long c = pbf_exp_approx(result, x, wp);

        failures += check_error_bound(
            "exp", exp_inputs[i], x, result, wp, c,
            exact, approx, error, relative, bound);
    }

    mpfr_clear(mx);
    mpfr_clear(exact);
    mpfr_clear(approx);
    mpfr_clear(error);
    mpfr_clear(relative);
    mpfr_clear(bound);

    pbf_clear(x);
    pbf_clear(result);

    printf("\nTotal bound failures: %d\n", failures);
    return failures ? 1 : 0;
}

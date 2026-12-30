#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PREC 2048
#define WORK_PREC  4096

typedef struct {
    const char *name;
    mpfr_rnd_t mpfr;
    pbf_rnd_t pbf;
} rounding_mode;

static const rounding_mode modes[] = {
    { "RNDN",  MPFR_RNDN, PBF_RNDN  },
    { "RNDZ",  MPFR_RNDZ, PBF_RNDZ  },
    { "RNDU",  MPFR_RNDU, PBF_RNDU  },
    { "RNDD",  MPFR_RNDD, PBF_RNDD  },
    { "RNDA",  MPFR_RNDA, PBF_RNDA  },
    { "RNDF",  MPFR_RNDN, PBF_RNDF  },
    { "RNDNA", MPFR_RNDN, PBF_RNDNA }
};

static unsigned comparisons;
static unsigned failures;
static unsigned certification_failures;

/* hassan: Convert an MPFR value to PBF through its exact binary significand. */
static int mpfr_to_pbf_exact(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);

    if (!digits)
        return -1;

    size_t len = strlen(digits);
    size_t ndigits = len;

    if (digits[0] == '-' || digits[0] == '+')
        ndigits--;

    char *text = malloc(len + 48);
    if (!text) {
        mpfr_free_str(digits);
        return -1;
    }

    long shift = (long)e - (long)ndigits;
    snprintf(text, len + 48, "%sp%ld", digits, shift);

    int ret = pbf_set_str(dst, text, 2, PBF_RNDN);

    free(text);
    mpfr_free_str(digits);
    return ret;
}

/* hassan: Convert a finite PBF result exactly to sufficiently precise MPFR. */
static int pbf_to_mpfr_exact(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *digits = pbf_get_str(
        NULL, &e, 2, (size_t)pbf_get_prec(src), src, PBF_RNDN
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

/*
 * hassan: Compare pbf_exp against MPFR using the exact PBF input.
 * A return value of -2 is counted separately as a certification failure.
 */
static void check_case(
    mpfr_srcptr constructed_x,
    const char *case_name,
    pbf_prec_t precision,
    const rounding_mode *mode)
{
    pbf_t px, result;
    mpfr_t exact_input, reference, converted;

    pbf_init2(px, INPUT_PREC);
    pbf_init2(result, precision);

    mpfr_init2(exact_input, WORK_PREC);
    mpfr_init2(reference, precision);
    mpfr_init2(converted, WORK_PREC);

    if (mpfr_to_pbf_exact(px, constructed_x) != 0 ||
        pbf_to_mpfr_exact(exact_input, px) != 0) {
        printf("FAIL conversion: %s\n", case_name);
        failures++;
        goto cleanup;
    }

    int expected = mpfr_exp(reference, exact_input, mode->mpfr);
    int actual = pbf_exp(result, px, mode->pbf);

    comparisons++;

    if (actual == -2) {
        certification_failures++;
        failures++;
        printf("FAIL certification: %-36s precision=%ld mode=%s\n",
               case_name, (long)precision, mode->name);
        goto cleanup;
    }

    int conversion = pbf_to_mpfr_exact(converted, result);
    int equal = conversion == 0 &&
                mpfr_equal_p(reference, converted);

    if (!equal || actual != expected) {
        printf("\nFAIL hard-round case: %s\n", case_name);
        printf("precision=%ld mode=%s PBF ternary=%d MPFR ternary=%d\n",
               (long)precision, mode->name, actual, expected);
        printf("input: ");
        mpfr_printf("%.40Re\n", exact_input);
        printf("reference: ");
        mpfr_printf("%.40Re\n", reference);
        printf("PBF value: ");
        mpfr_printf("%.40Re\n", converted);
        printf("value_equal=%d conversion=%d\n", equal, conversion);
        failures++;
    }

cleanup:
    mpfr_clear(converted);
    mpfr_clear(reference);
    mpfr_clear(exact_input);
    pbf_clear(result);
    pbf_clear(px);
}

/*
 * hassan: Generate inputs whose exponentials lie close to rounding
 * midpoints immediately above and below 1.
 *
 * Above 1, the midpoint is 1 + 2^-p.
 * Below 1, the midpoint is 1 - 2^-(p+1).
 *
 * The target is displaced by +/- 2^-k, and x=log(target).
 * The input is then rounded to INPUT_PREC bits before the reference
 * exponential is computed, so the comparison uses the exact PBF input.
 */
static void check_hard_rounding(void)
{
    static const pbf_prec_t precisions[] = { 53, 128, 256, 512 };
    static const unsigned offsets[] = { 576, 1024, 1536, 1900 };

    mpfr_t midpoint, delta, target, x;
    mpfr_inits2(WORK_PREC, midpoint, delta, target, x, (mpfr_ptr)0);

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]); ++pi) {
        pbf_prec_t p = precisions[pi];

        for (int side = 0; side < 2; ++side) {
            if (side == 0) {
                mpfr_set_ui(midpoint, 1, MPFR_RNDN);
                mpfr_set_ui_2exp(delta, 1, -(mpfr_exp_t)p, MPFR_RNDN);
                mpfr_add(midpoint, midpoint, delta, MPFR_RNDN);
            } else {
                mpfr_set_ui(midpoint, 1, MPFR_RNDN);
                mpfr_set_ui_2exp(
                    delta, 1, -((mpfr_exp_t)p + 1), MPFR_RNDN
                );
                mpfr_sub(midpoint, midpoint, delta, MPFR_RNDN);
            }

            for (size_t oi = 0;
                 oi < sizeof(offsets) / sizeof(offsets[0]); ++oi) {
                unsigned k = offsets[oi];

                mpfr_set_ui_2exp(
                    delta, 1, -(mpfr_exp_t)k, MPFR_RNDN
                );

                for (int direction = -1; direction <= 1; direction += 2) {
                    if (direction < 0)
                        mpfr_sub(target, midpoint, delta, MPFR_RNDN);
                    else
                        mpfr_add(target, midpoint, delta, MPFR_RNDN);

                    if (mpfr_sgn(target) <= 0) {
                        printf("FAIL invalid generated target\n");
                        failures++;
                        continue;
                    }

                    mpfr_log(x, target, MPFR_RNDN);

                    char name[128];
                    snprintf(name, sizeof(name),
                             "%s-midpoint p=%ld offset=2^-%u dir=%+d",
                             side == 0 ? "above-one" : "below-one",
                             (long)p, k, direction);

                    for (size_t mi = 0;
                         mi < sizeof(modes) / sizeof(modes[0]); ++mi) {
                        check_case(x, name, p, &modes[mi]);
                    }
                }
            }
        }
    }

    mpfr_clears(x, target, delta, midpoint, (mpfr_ptr)0);
}

int main(void)
{
    mpfr_exp_t old_emin = mpfr_get_emin();
    mpfr_exp_t old_emax = mpfr_get_emax();

    if (mpfr_set_emax((mpfr_exp_t)PBF_EMAX) != 0 ||
        mpfr_set_emin((mpfr_exp_t)PBF_EMIN) != 0) {
        fprintf(stderr, "Could not configure MPFR exponent range\n");
        return 1;
    }

    printf("Hard-rounding MPFR differential test\n");
    printf("Input precision: %d bits; construction precision: %d bits\n",
           INPUT_PREC, WORK_PREC);

    check_hard_rounding();

    printf("\nComparisons:             %u\n", comparisons);
    printf("Certification failures: %u\n", certification_failures);
    printf("Total failures:          %u\n", failures);

    mpfr_set_emin(old_emin);
    mpfr_set_emax(old_emax);

    return failures ? 1 : 0;
}

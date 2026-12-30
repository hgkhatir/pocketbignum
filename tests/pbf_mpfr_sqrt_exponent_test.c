#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PREC 384
#define REF_PREC   1024

typedef struct {
    const char *name;
    mpfr_rnd_t mpfr;
    pbf_rnd_t pbf;
} rounding_mode;

static const rounding_mode modes[] = {
    { "RNDN", MPFR_RNDN, PBF_RNDN },
    { "RNDZ", MPFR_RNDZ, PBF_RNDZ },
    { "RNDU", MPFR_RNDU, PBF_RNDU },
    { "RNDD", MPFR_RNDD, PBF_RNDD }
};

static unsigned failures;
static unsigned comparisons;

/* Exact MPFR -> PBF conversion through a binary significand. */
static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);

    if (!digits)
        return -1;

    size_t len = strlen(digits);
    size_t ndigits = len;

    if (digits[0] == '-' || digits[0] == '+')
        ndigits--;

    char *input = malloc(len + 40);
    if (!input) {
        mpfr_free_str(digits);
        return -1;
    }

    long shift = (long)e - (long)ndigits;
    snprintf(input, len + 40, "%sp%ld", digits, shift);

    int ret = pbf_set_str(dst, input, 2, PBF_RNDN);

    free(input);
    mpfr_free_str(digits);
    return ret;
}

/* Exact PBF -> MPFR conversion at sufficient destination precision. */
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

static void check_one(
    mpfr_srcptr input,
    const char *case_name,
    pbf_exp_t input_exponent,
    pbf_prec_t precision,
    const rounding_mode *mode)
{
    pbf_t px, result;
    mpfr_t reference, converted;

    pbf_init2(px, INPUT_PREC);
    pbf_init2(result, precision);

    mpfr_init2(reference, REF_PREC);
    mpfr_init2(converted, REF_PREC);

    if (mpfr_to_pbf(px, input) != 0) {
        printf("FAIL input conversion: %s\n", case_name);
        failures++;
        goto cleanup;
    }

    mpfr_set_prec(reference, (mpfr_prec_t)precision);
    int mpfr_tern = mpfr_sqrt(reference, input, mode->mpfr);
    int pbf_tern = pbf_sqrt(result, px, mode->pbf);

    int conversion = pbf_to_mpfr(converted, result);
    int equal = conversion == 0 &&
                mpfr_equal_p(reference, converted);

    comparisons++;

    if (!equal || pbf_tern != mpfr_tern) {
        mpfr_exp_t er = 0, ec = 0;
        pbf_exp_t ep = 0;

        char *rs = mpfr_get_str(NULL, &er, 2, 0,
                                reference, MPFR_RNDN);
        char *cs = mpfr_get_str(NULL, &ec, 2, 0,
                                converted, MPFR_RNDN);
        char *ps = pbf_get_str(NULL, &ep, 2,
                               (size_t)pbf_get_prec(result),
                               result, PBF_RNDN);

        printf("\nDIAGNOSTIC %s / %s\n", case_name, mode->name);
        printf("input MPFR exponent: %ld\n",
               (long)mpfr_get_exp(input));
        printf("PBF result exponent: %ld\n", (long)ep);
        printf("MPFR reference exponent: %ld\n", (long)er);
        printf("MPFR converted exponent: %ld\n", (long)ec);
        printf("PBF ternary=%d MPFR ternary=%d conversion=%d\n",
               pbf_tern, mpfr_tern, conversion);
        printf("PBF result:      %s\n", ps ? ps : "(null)");
        printf("MPFR reference:  %s\n", rs ? rs : "(null)");
        printf("MPFR converted:  %s\n", cs ? cs : "(null)");

        if (ps) pbf_free_str(ps);
        if (rs) mpfr_free_str(rs);
        if (cs) mpfr_free_str(cs);
    }

    if (!equal || pbf_tern != mpfr_tern) {
        printf(
            "FAIL %-18s input_exp=%ld precision=%ld mode=%s "
            "ternary(PBF=%d MPFR=%d) equal=%d\n",
            case_name,
            (long)input_exponent,
            (long)precision,
            mode->name,
            pbf_tern,
            mpfr_tern,
            equal
        );
        failures++;
    }

cleanup:
    mpfr_clear(converted);
    mpfr_clear(reference);
    pbf_clear(result);
    pbf_clear(px);
}

/*
 * Generate three values with the requested MPFR exponent:
 *
 *   1.0 * 2^(E-1)
 *   1.5 * 2^(E-1)
 *   nextbelow(2.0) * 2^(E-1)
 */
static void check_exponent(pbf_exp_t exponent)
{
    static const pbf_prec_t precisions[] = {
        53, 128, 256, 512
    };

    static const char *names[] = {
        "lower significand",
        "middle significand",
        "upper significand"
    };

    mpfr_t input;
    mpfr_init2(input, INPUT_PREC);

    for (int value = 0; value < 3; value++) {
        if (value == 0) {
            mpfr_set_ui(input, 1, MPFR_RNDN);
            mpfr_mul_2si(input, input, (long)exponent - 1,
                         MPFR_RNDN);
        } else if (value == 1) {
            mpfr_set_ui(input, 3, MPFR_RNDN);
            mpfr_div_2ui(input, input, 1, MPFR_RNDN);
            mpfr_mul_2si(input, input, (long)exponent - 1,
                         MPFR_RNDN);
        } else {
            mpfr_set_ui(input, 2, MPFR_RNDN);
            mpfr_nextbelow(input);
            mpfr_mul_2si(input, input, (long)exponent - 1,
                         MPFR_RNDN);
        }

        if (mpfr_zero_p(input) || mpfr_inf_p(input) ||
            (long)mpfr_get_exp(input) != (long)exponent) {
            printf("FAIL input construction: exponent=%ld value=%d\n",
                   (long)exponent, value);
            failures++;
            continue;
        }

        for (size_t pi = 0;
             pi < sizeof(precisions) / sizeof(precisions[0]);
             pi++) {
            for (size_t mi = 0;
                 mi < sizeof(modes) / sizeof(modes[0]);
                 mi++) {
                check_one(
                    input,
                    names[value],
                    exponent,
                    precisions[pi],
                    &modes[mi]
                );
            }
        }
    }

    mpfr_clear(input);
}

int main(void)
{
    mpfr_exp_t old_emin = mpfr_get_emin();
    mpfr_exp_t old_emax = mpfr_get_emax();

    /* Match MPFR's exponent range to PocketBignum. */
    if (mpfr_set_emax((mpfr_exp_t)PBF_EMAX) != 0 ||
        mpfr_set_emin((mpfr_exp_t)PBF_EMIN) != 0) {
        fprintf(stderr, "Could not configure MPFR exponent range\n");
        return 1;
    }

    printf("PocketBignum exponent range: [%ld, %ld]\n",
           (long)PBF_EMIN, (long)PBF_EMAX);

    printf("\n===== LOWER EXPONENT BOUNDARY =====\n");
    check_exponent(PBF_EMIN);
    check_exponent(PBF_EMIN + 1);

    printf("\n===== UPPER EXPONENT BOUNDARY =====\n");
    check_exponent(PBF_EMAX - 1);
    check_exponent(PBF_EMAX);

    /* Restore MPFR's process-global exponent range. */
    if (mpfr_set_emin(old_emin) != 0 ||
        mpfr_set_emax(old_emax) != 0) {
        fprintf(stderr, "WARNING: could not restore MPFR exponent range\n");
        failures++;
    }

    pbf_free_cache();

    printf("\n===== SUMMARY =====\n");
    printf("Comparisons: %u\n", comparisons);
    printf("Failures:    %u\n", failures);

    return failures ? 1 : 0;
}

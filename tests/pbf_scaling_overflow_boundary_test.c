#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <string.h>

#define INPUT_PREC 1024
#define RESULT_PREC 53

typedef struct {
    const char *name;
    pbf_rnd_t pbf;
    mpfr_rnd_t mpfr;
} test_mode;

static const test_mode modes[] = {
    {"RNDN", PBF_RNDN, MPFR_RNDN},
    {"RNDZ", PBF_RNDZ, MPFR_RNDZ},
    {"RNDU", PBF_RNDU, MPFR_RNDU},
    {"RNDD", PBF_RNDD, MPFR_RNDD},
    {"RNDA", PBF_RNDA, MPFR_RNDA},
    {"RNDNA", PBF_RNDNA, MPFR_RNDN}
};

static unsigned checks, failures;

static int same_value(pbf_srcptr p, mpfr_srcptr m)
{
    if (pbf_inf_p(p))
        return mpfr_inf_p(m) &&
               pbf_signbit(p) == (mpfr_signbit(m) != 0);

    if (pbf_zero_p(p))
        return mpfr_zero_p(m) &&
               pbf_signbit(p) == (mpfr_signbit(m) != 0);

    pbf_exp_t pe = 0;
    mpfr_exp_t me = 0;

    char *ps = pbf_get_str(NULL, &pe, 2, RESULT_PREC, p, PBF_RNDN);
    char *ms = mpfr_get_str(NULL, &me, 2, RESULT_PREC, m, MPFR_RNDN);

    int equal = ps && ms && pe == me && strcmp(ps, ms) == 0;

    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);

    return equal;
}

static int sign_of(int x)
{
    return (x > 0) - (x < 0);
}

/*
 * Construct:
 *   T - 2^-512
 *   T
 *   T + 2^-512
 *
 * where T = 1 - 2^-54.
 * Scaling by 2^PBF_EMAX produces values around the overflow threshold
 * for a 53-bit destination.
 */
static void check_case(const char *name, int sign, int offset)
{
    pbf_t x, delta, result;
    mpfr_t mx, md, reference;

    pbf_init2(x, INPUT_PREC);
    pbf_init2(delta, INPUT_PREC);
    pbf_init2(result, RESULT_PREC);

    mpfr_init2(mx, INPUT_PREC);
    mpfr_init2(md, INPUT_PREC);
    mpfr_init2(reference, RESULT_PREC);

    pbf_set_ui(x, 1, PBF_RNDN);
    pbf_set_ui_2exp(delta, 1, -54, PBF_RNDN);
    pbf_sub(x, x, delta, PBF_RNDN);

    mpfr_set_ui(mx, 1, MPFR_RNDN);
    mpfr_set_ui_2exp(md, 1, -54, MPFR_RNDN);
    mpfr_sub(mx, mx, md, MPFR_RNDN);

    if (offset != 0) {
        pbf_set_ui_2exp(delta, 1, -512, PBF_RNDN);
        mpfr_set_ui_2exp(md, 1, -512, MPFR_RNDN);

        if (offset < 0) {
            pbf_sub(x, x, delta, PBF_RNDN);
            mpfr_sub(mx, mx, md, MPFR_RNDN);
        } else {
            pbf_add(x, x, delta, PBF_RNDN);
            mpfr_add(mx, mx, md, MPFR_RNDN);
        }
    }

    if (sign < 0) {
        pbf_neg(x, x, PBF_RNDN);
        mpfr_neg(mx, mx, MPFR_RNDN);
    }

    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        int pr = pbf_mul_2si(
            result, x, PBF_EMAX, modes[i].pbf
        );

        int mr = mpfr_mul_2si(
            reference, mx, (long)PBF_EMAX, modes[i].mpfr
        );

        int equal = same_value(result, reference);
        int ternary_equal = sign_of(pr) == sign_of(mr);

        checks++;

        if (!equal || !ternary_equal) {
            failures++;
            printf("FAIL %-12s sign=%d mode=%s "
                   "value=%d ternary=%d PBF=%d MPFR=%d\n",
                   name, sign, modes[i].name,
                   equal, ternary_equal, pr, mr);
        }
    }

    /* hassan: Direct unsigned-wrapper check at the overflow boundary. */
    {
        unsigned long shift = (unsigned long)PBF_EMAX;

        for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
            int pr = pbf_mul_2ui(result, x, shift, modes[i].pbf);
            int mr = mpfr_mul_2ui(reference, mx, shift, modes[i].mpfr);

            int equal = same_value(result, reference);
            int ternary_equal = sign_of(pr) == sign_of(mr);

            checks++;

            if (!equal || !ternary_equal) {
                failures++;
                printf("FAIL mul_2ui %-12s sign=%d mode=%s "
                       "value=%d ternary=%d PBF=%d MPFR=%d\\n",
                       name, sign, modes[i].name,
                       equal, ternary_equal, pr, mr);
            }
        }
    }

    pbf_clear(x);
    pbf_clear(delta);
    pbf_clear(result);

    mpfr_clear(mx);
    mpfr_clear(md);
    mpfr_clear(reference);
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

    printf("Overflow boundary: PBF_EMAX=%ld, output precision=%d\n",
           (long)PBF_EMAX, RESULT_PREC);

    for (int sign = 1; sign >= -1; sign -= 2) {
        check_case("below threshold", sign, -1);
        check_case("exact threshold", sign, 0);
        check_case("above threshold", sign, 1);
    }

    if (mpfr_set_emin(old_emin) != 0 ||
        mpfr_set_emax(old_emax) != 0) {
        fprintf(stderr, "WARNING: could not restore MPFR exponent range\n");
        failures++;
    }

    printf("\nChecks: %u\nFailures: %u\n", checks, failures);
    return failures ? 1 : 0;
}

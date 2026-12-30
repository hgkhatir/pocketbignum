#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int checks;
static int failures;

static void check(int ok, const char *name)
{
    ++checks;
    if (!ok) {
        ++failures;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *digits = pbf_get_str(
        NULL, &e, 2, (size_t)pbf_get_prec(src), src, PBF_RNDN
    );

    if (!digits)
        return 0;

    int ret = mpfr_set_str(dst, digits, 2, MPFR_RNDN);

    if (ret == 0) {
        size_t n = strlen(digits);

        if (digits[0] == '-' || digits[0] == '+')
            --n;

        long shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(digits);
    return ret == 0;
}

static void run_case(pbf_prec_t prec, unsigned long numerator,
                     unsigned long denominator, const char *name)
{
    pbf_t a, lo, hi;
    mpfr_t ma, ref_lo, ref_hi, ml, mh;
    int rc;
    int mpfr_initialized = 0;

    pbf_init2(a, prec);
    pbf_init2(lo, prec);
    pbf_init2(hi, prec);

    mpfr_init2(ma, 4352);
    mpfr_init2(ref_lo, 4352);
    mpfr_init2(ref_hi, 4352);
    mpfr_init2(ml, 4352);
    mpfr_init2(mh, 4352);
    mpfr_initialized = 1;


    check(pbf_set_ui(a, numerator, PBF_RNDN) >= -1,
          "set numerator");

    if (denominator != 1) {
        pbf_t d;
        pbf_init2(d, prec);
        check(pbf_set_ui(d, denominator, PBF_RNDN) >= -1,
              "set denominator");
        check(pbf_div(a, a, d, PBF_RNDN) >= -1,
              "construct exact dyadic input");
        pbf_clear(d);
    }

    rc = pbf_exp_taylor_interval(lo, hi, a);
    check(rc == 0, name);

    if (rc == 0) {
        int converted =
            pbf_to_mpfr(ma, a) &&
            pbf_to_mpfr(ml, lo) &&
            pbf_to_mpfr(mh, hi);

        check(converted, "PocketBignum to MPFR conversion");

        if (converted) {
            /* Directed reference enclosure of exact exp(a). */
            mpfr_exp(ref_lo, ma, MPFR_RNDD);
            mpfr_exp(ref_hi, ma, MPFR_RNDU);

            check(mpfr_cmp(ml, ref_lo) <= 0,
                  "lower <= exact exp(a)");
            check(mpfr_cmp(mh, ref_hi) >= 0,
                  "upper >= exact exp(a)");
            check(mpfr_cmp(ml, mh) < 0 || numerator == 0,
                  "lower < upper (except exp(0))");

            if (numerator == 0) {
                check(mpfr_cmp_ui(ml, 1) == 0,
                      "exp(0) lower equals 1");
                check(mpfr_cmp_ui(mh, 1) == 0,
                      "exp(0) upper equals 1");
            }
        }
    }

    if (mpfr_initialized) {
        mpfr_clear(mh);
        mpfr_clear(ml);
        mpfr_clear(ref_hi);
        mpfr_clear(ref_lo);
        mpfr_clear(ma);
    }

}

int main(void)
{
    const pbf_prec_t precisions[] = {53, 256, 1024, 4096};
    size_t i;

    for (i = 0; i < sizeof(precisions) / sizeof(precisions[0]); ++i) {
        pbf_prec_t p = precisions[i];

        run_case(p, 0, 1, "exp(0)");
        run_case(p, 1, 16, "exp(1/16)");
        run_case(p, 1, 4, "exp(1/4)");
        run_case(p, 1, 2, "exp(1/2)");
    }

    printf("checks=%d failures=%d limbs=%d\n",
           checks, failures, PBN_B);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

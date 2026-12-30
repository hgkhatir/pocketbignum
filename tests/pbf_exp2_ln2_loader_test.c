#include <gmp.h>
#include <mpfr.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define REF_PREC 8192

static unsigned long checks;
static unsigned long failures;

/* Exact PBF -> MPFR conversion, following pbf_exp_mpfr_test.c. */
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

static void check_precision(pbf_prec_t precision, mpfr_srcptr reference)
{
    pbf_t lo, hi;
    mpfr_t ml, mh;
    int rc;
    int conversion_lo, conversion_hi;
    int order, lower_ok, upper_ok;

    checks++;

    pbf_init2(lo, precision);
    pbf_init2(hi, precision);

    mpfr_init2(ml, REF_PREC);
    mpfr_init2(mh, REF_PREC);

    rc = pbf_exp2_load_ln2(lo, hi);

    if (rc != 0) {
        fprintf(stderr,
                "FAIL loader: precision=%ld rc=%d\n",
                (long)precision, rc);
        failures++;
        goto cleanup;
    }

    order = pbf_cmp_v(pbf_view_of(lo), pbf_view_of(hi));

    conversion_lo = pbf_to_mpfr(ml, lo);
    conversion_hi = pbf_to_mpfr(mh, hi);

    if (conversion_lo != 0 || conversion_hi != 0) {
        fprintf(stderr,
                "FAIL conversion: precision=%ld lo=%d hi=%d\n",
                (long)precision, conversion_lo, conversion_hi);
        failures++;
        goto cleanup;
    }

    lower_ok = mpfr_cmp(ml, reference) <= 0;
    upper_ok = mpfr_cmp(mh, reference) >= 0;

    if (order >= 0 || !lower_ok || !upper_ok) {
        fprintf(stderr,
                "FAIL enclosure: precision=%ld order=%d "
                "lower_ok=%d upper_ok=%d\n",
                (long)precision, order, lower_ok, upper_ok);

        mpfr_printf("  lower:     %.80Re\n", ml);
        mpfr_printf("  reference: %.80Re\n", reference);
        mpfr_printf("  upper:     %.80Re\n", mh);

        failures++;
    } else {
        printf("PASS precision=%ld: lo < ln(2) < hi\n",
               (long)precision);
    }

cleanup:
    mpfr_clear(mh);
    mpfr_clear(ml);
    pbf_clear(hi);
    pbf_clear(lo);
}

int main(void)
{
    static const pbf_prec_t precisions[] = {
        53, 256, 1024, 4096
    };

    mpfr_t reference;
    size_t i;

    mpfr_init2(reference, REF_PREC);
    mpfr_const_log2(reference, MPFR_RNDN);

    for (i = 0; i < sizeof(precisions) / sizeof(precisions[0]); ++i)
        check_precision(precisions[i], reference);

    mpfr_clear(reference);

    printf("\nchecks=%lu failures=%lu limbs=%d\n",
           checks, failures, PBN_B);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

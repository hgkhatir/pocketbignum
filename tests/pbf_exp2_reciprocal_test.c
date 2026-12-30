#include <gmp.h>
#include <mpfr.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define REF_PREC 512

static unsigned long checks;
static unsigned long failures;

static const pbf_rnd_t pbf_modes[] = {
    PBF_RNDN, PBF_RNDNA, PBF_RNDZ, PBF_RNDA,
    PBF_RNDU, PBF_RNDD, PBF_RNDF
};

static const mpfr_rnd_t mpfr_modes[] = {
    MPFR_RNDN, MPFR_RNDN, MPFR_RNDZ, MPFR_RNDA,
    MPFR_RNDU, MPFR_RNDD, MPFR_RNDN
};

static int compare_pbf_mpfr(pbf_srcptr p, mpfr_srcptr m)
{
    if (mpfr_zero_p(m))
        return pbf_zero_p(p);

    if (mpfr_inf_p(m))
        return pbf_inf_p(p) &&
               ((mpfr_sgn(m) < 0) == (pbf_sgn(p) < 0));

    if (mpfr_nan_p(m))
        return pbf_nan_p(p);

    if (pbf_nan_p(p) || pbf_inf_p(p) || pbf_zero_p(p))
        return 0;

    long pe;
    mpfr_exp_t me;

    char *ps = pbf_get_str(NULL, &pe, 2, 0, p, PBF_RNDN);
    char *ms = mpfr_get_str(NULL, &me, 2, 0, m, MPFR_RNDN);

    int equal = ps && ms && pe == (long)me && strcmp(ps, ms) == 0;

    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);

    return equal;
}

static int make_denominator(pbf_t *d, mpz_t z,
                            const char *decimal, pbf_prec_t precision)
{
    if (mpz_set_str(z, decimal, 10) != 0)
        return -1;

    if (mpz_sgn(z) <= 0)
        return -1;

    pbf_init2(*d, precision);

    /* Import the exact integer into PocketBignum. */
    size_t count = 0;
    mpz_export(NULL, &count, -1, sizeof(pbn_limb), 0, 0, z);

    pbn_limb *limbs = calloc(count ? count : 1, sizeof(pbn_limb));
    if (!limbs) {
        pbf_clear(*d);
        return -1;
    }

    mpz_export(limbs, &count, -1, sizeof(pbn_limb), 0, 0, z);

    pbf_view v = {
        PBF_C_NUM, 1, limbs, (pbn_size)count, 0,
        (long)mpz_sizeinbase(z, 2)
    };

    int rc = pbf_set_v(*d, v, PBF_RNDN,1);

    free(limbs);
    return rc == 0 ? 0 : -1;
}

static void check_case(const char *decimal, pbf_prec_t precision)
{
    pbf_t denominator, result;
    mpz_t z;
    mpfr_t exact, reference;

    mpz_init(z);
    mpfr_init2(exact, REF_PREC);
    mpfr_init2(reference, precision);

    checks++;

    if (make_denominator(&denominator, z, decimal, REF_PREC) != 0) {
        fprintf(stderr, "FAIL denominator setup: %s\n", decimal);
        failures++;
        goto cleanup_mpfr;
    }

    pbf_init2(result, precision);

    /* Exact denominator, then direct target-precision MPFR division. */
    mpfr_set_z(exact, z, MPFR_RNDN);

    for (size_t i = 0; i < sizeof(pbf_modes) / sizeof(pbf_modes[0]); ++i) {
        int ptern, mtern;

        ptern = pbf_exp2_reciprocal_try(
            result, pbf_view_of(denominator), pbf_modes[i]);

        mtern = mpfr_ui_div(reference, 1, exact, mpfr_modes[i]);

        int value_ok = compare_pbf_mpfr(result, reference);
        int ternary_ok =
            ((ptern > 0) == (mtern > 0)) &&
            ((ptern < 0) == (mtern < 0));

        if (ptern == -2 || !value_ok || !ternary_ok) {
            long pe = 0;
            char *ps = pbf_get_str(
                NULL, &pe, 2, 0, result, PBF_RNDN
            );

            if (ps) {
                fprintf(stderr, "  PBF binary: %s * 2^(%ld)\n", ps, pe);
                pbf_free_str(ps);
            } else {
                fprintf(stderr, "  PBF binary conversion failed\n");
            }

            mpfr_printf("  MPFR result: %.80Re\n", reference);

            failures++;
        }
    }

    pbf_clear(result);
    pbf_clear(denominator);

cleanup_mpfr:
    mpfr_clear(reference);
    mpfr_clear(exact);
    mpz_clear(z);
}

static void check_invalid_denominators(void)
{
    pbf_t result;
    pbf_tmp_t saved_ = {0};
    pbf_ptr saved;

    pbf_init2(result, 53);
    saved = pbf_log_tmp_init(&saved_, 53);

    if (!saved) {
        failures++;
        pbf_clear(result);
        return;
    }

    pbf_set_ui(result, 17, PBF_RNDN);
    pbf_set(saved, result, PBF_RNDN);

    pbf_view invalid;
    memset(&invalid, 0, sizeof(invalid));

    checks++;
    int rc = pbf_exp2_reciprocal_try(result, invalid, PBF_RNDN);

    if (rc != -2 || pbf_cmp_v(pbf_view_of(result),
                              pbf_view_of(saved)) != 0) {
        fprintf(stderr, "FAIL invalid denominator handling\n");
        failures++;
    }

    pbf_log_tmp_clear(&saved_);
    pbf_clear(result);
}

int main(void)
{
    static const char *denominators[] = {
        "1", "2", "3", "5", "7",
        "4294967295",
        "4294967296",
        "18446744073709551615",
        "18446744073709551617",
        "123456789012345678901234567890123456789"
    };

    static const pbf_prec_t precisions[] = { 2, 53, 128, 256 };

    for (size_t i = 0;
         i < sizeof(denominators) / sizeof(denominators[0]); ++i) {
        for (size_t j = 0;
             j < sizeof(precisions) / sizeof(precisions[0]); ++j) {
            check_case(denominators[i], precisions[j]);
        }
    }

    check_invalid_denominators();

    printf("checks=%lu failures=%lu limbs=%d\n",
           checks, failures, PBN_B);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

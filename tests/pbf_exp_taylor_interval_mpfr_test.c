#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define INPUT_PREC 512
#define REF_PREC   2048

static unsigned long checks;
static unsigned long failures;

static int pbf_to_mpfr_exact(mpfr_ptr dst, pbf_srcptr src)
{
    long e;
    char *digits = pbf_get_str(
        NULL, &e, 2, pbf_get_prec(src), src, PBF_RNDN
    );

    if (!digits)
        return -1;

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

static void check_case(const char *input, pbf_prec_t precision)
{
    pbf_t a, lo, hi;
    mpfr_t exact, ref_lo, ref_hi, actual_lo, actual_hi;
    int rc;

    pbf_init2(a, INPUT_PREC);
    pbf_init2(lo, precision);
    pbf_init2(hi, precision);

    mpfr_init2(exact, REF_PREC);
    mpfr_init2(ref_lo, REF_PREC);
    mpfr_init2(ref_hi, REF_PREC);
    mpfr_init2(actual_lo, REF_PREC);
    mpfr_init2(actual_hi, REF_PREC);

    checks++;

    if (pbf_set_str(a, input, 10, PBF_RNDN) != 0 ||
        pbf_to_mpfr_exact(exact, a) != 0) {
        fprintf(stderr, "FAIL input conversion: %s\n", input);
        failures++;
        goto cleanup;
    }

    rc = pbf_exp_taylor_interval(lo, hi, a);

    if (rc != 0) {
        fprintf(stderr,
                "FAIL Taylor helper: input=%s precision=%ld rc=%d\n",
                input, (long)precision, rc);
        failures++;
        goto cleanup;
    }

    if (pbf_cmp(lo, hi) > 0 ||
        pbf_cmp_ui(lo, 0) <= 0 ||
        pbf_cmp_ui(hi, 0) <= 0) {
        fprintf(stderr,
                "FAIL interval ordering/positivity: input=%s precision=%ld\n",
                input, (long)precision);
        failures++;
        goto cleanup;
    }

    mpfr_exp(ref_lo, exact, MPFR_RNDD);
    mpfr_exp(ref_hi, exact, MPFR_RNDU);

    if (pbf_to_mpfr_exact(actual_lo, lo) != 0 ||
        pbf_to_mpfr_exact(actual_hi, hi) != 0) {
        fprintf(stderr,
                "FAIL endpoint conversion: input=%s precision=%ld\n",
                input, (long)precision);
        failures++;
        goto cleanup;
    }

    /*
     * Strong enclosure check:
     *
     * actual_lo <= MPFR downward reference <= exp(exact)
     * actual_hi >= MPFR upward reference   >= exp(exact)
     */
    if (mpfr_cmp(actual_lo, ref_lo) > 0 ||
        mpfr_cmp(actual_hi, ref_hi) < 0) {
        fprintf(stderr,
                "FAIL enclosure: input=%s precision=%ld\n",
                input, (long)precision);
        mpfr_printf("  lower:    %.40Re\n", actual_lo);
        mpfr_printf("  ref down: %.40Re\n", ref_lo);
        mpfr_printf("  ref up:   %.40Re\n", ref_hi);
        mpfr_printf("  upper:    %.40Re\n", actual_hi);
        failures++;
    }

cleanup:
    mpfr_clear(actual_hi);
    mpfr_clear(actual_lo);
    mpfr_clear(ref_hi);
    mpfr_clear(ref_lo);
    mpfr_clear(exact);

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(a);
}

static void check_invalid_domain(void)
{
    pbf_t a, lo, hi, old_lo, old_hi;

    pbf_init2(a, INPUT_PREC);
    pbf_init2(lo, 128);
    pbf_init2(hi, 128);
    pbf_init2(old_lo, 128);
    pbf_init2(old_hi, 128);

    pbf_set_str(a, "0.75", 10, PBF_RNDN);
    pbf_set_ui(lo, 17, PBF_RNDN);
    pbf_set_ui(hi, 19, PBF_RNDN);
    pbf_set(old_lo, lo, PBF_RNDN);
    pbf_set(old_hi, hi, PBF_RNDN);

    checks++;

    if (pbf_exp_taylor_interval(lo, hi, a) == 0 ||
        pbf_cmp(lo, old_lo) != 0 ||
        pbf_cmp(hi, old_hi) != 0) {
        fprintf(stderr, "FAIL invalid-domain handling\n");
        failures++;
    }

    pbf_clear(old_hi);
    pbf_clear(old_lo);
    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(a);
}

int main(void)
{
    static const char *inputs[] = {
        "0",
        "0.0000000000000000000000000000000000001",
        "0.0000001",
        "0.001",
        "0.0625",
        "0.125",
        "0.2",
        "0.25",
        "0.3125",
        "0.375",
        "0.4375",
        "0.49",
        "0.499999999999999999999999999999999999"
    };

    static const pbf_prec_t precisions[] = {
        1, 2, 3, 24, 53, 128, 256, 512
    };

    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        for (size_t j = 0;
             j < sizeof(precisions) / sizeof(precisions[0]); ++j) {
            check_case(inputs[i], precisions[j]);
        }
    }

    check_invalid_domain();

    printf("Taylor interval checks: %lu\n", checks);
    printf("Failures: %lu\n", failures);

    return failures ? 1 : 0;
}

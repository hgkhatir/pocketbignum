#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PREC 256
#define REF_PREC 2048

static unsigned long attempts;
static unsigned long failures;

static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e;
    char *digits = pbf_get_str(
        NULL, &e, 2, pbf_get_prec(src), src, PBF_RNDN
    );

    if (!digits)
        return -1;

    size_t n = strlen(digits);
    size_t ndigits = n - (digits[0] == '-');

    if (mpfr_set_str(dst, digits, 2, MPFR_RNDN) != 0) {
        pbf_free_str(digits);
        return -1;
    }

    long shift = (long)e - (long)ndigits;

    if (shift >= 0)
        mpfr_mul_2si(dst, dst, shift, MPFR_RNDN);
    else
        mpfr_div_2si(dst, dst, -shift, MPFR_RNDN);

    pbf_free_str(digits);
    return 0;
}

static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);

    if (!digits)
        return -1;

    size_t n = strlen(digits);
    size_t ndigits = n - (digits[0] == '-');
    size_t needed = n + 48;
    char *input = malloc(needed);

    if (!input) {
        mpfr_free_str(digits);
        return -1;
    }

    snprintf(input, needed, "%sp%ld", digits, (long)e - (long)ndigits);

    int rc = pbf_set_str(dst, input, 2, PBF_RNDN);

    free(input);
    mpfr_free_str(digits);
    return rc;
}

static void check_case(
    const char *name,
    const char *x_text,
    const char *y_text,
    pbf_prec_t precision
)
{
    attempts++;

    pbf_t x, y, result;
    mpfr_t mx, my, reference, converted;

    pbf_init2(x, INPUT_PREC);
    pbf_init2(y, INPUT_PREC);
    pbf_init2(result, precision);

    mpfr_init2(mx, REF_PREC);
    mpfr_init2(my, REF_PREC);
    mpfr_init2(reference, precision);
    mpfr_init2(converted, REF_PREC);

    if (pbf_set_str(x, x_text, 10, PBF_RNDN) != 0 ||
        pbf_set_str(y, y_text, 10, PBF_RNDN) != 0 ||
        pbf_to_mpfr(mx, x) != 0 ||
        pbf_to_mpfr(my, y) != 0) {
        printf("FAIL %s: input conversion\n", name);
        failures++;
        goto cleanup;
    }

    int pbf_tern = pbf_pow(result, x, y, PBF_RNDNA);
    int mpfr_tern = mpfr_pow(reference, mx, my, MPFR_RNDN);

    if (pbf_tern == -2) {
        printf("FAIL %s: PBF returned uncertified status -2\n", name);
        failures++;
        goto cleanup;
    }

    if (pbf_to_mpfr(converted, result) != 0) {
        printf("FAIL %s: result conversion\n", name);
        failures++;
        goto cleanup;
    }

    if (!mpfr_equal_p(reference, converted) || pbf_tern != mpfr_tern) {
        printf(
            "FAIL %s precision=%ld: value=%s ternary=%s "
            "(PBF=%d MPFR=%d)\n",
            name, (long)precision,
            mpfr_equal_p(reference, converted) ? "OK" : "MISMATCH",
            pbf_tern == mpfr_tern ? "OK" : "MISMATCH",
            pbf_tern, mpfr_tern
        );

        if (!mpfr_equal_p(reference, converted)) {
            mpfr_printf("  MPFR: %.40Re\n", reference);
            mpfr_printf("  PBF:  %.40Re\n", converted);
        }

        failures++;
    }
    else {
        printf("PASS %s precision=%ld\n", name, (long)precision);
    }

cleanup:
    mpfr_clear(converted);
    mpfr_clear(reference);
    mpfr_clear(my);
    mpfr_clear(mx);
    pbf_clear(result);
    pbf_clear(y);
    pbf_clear(x);
}

int main(void)
{
    static const pbf_prec_t precisions[] = { 2, 3, 4, 8, 53, 128, 256 };

    for (size_t i = 0; i < sizeof(precisions) / sizeof(precisions[0]); ++i) {
        check_case("sqrt2", "2", "0.5", precisions[i]);
        check_case("sqrt2 reciprocal", "2", "-0.5", precisions[i]);
        check_case("cube-root2", "2", "0.333333333333333333333333333333333333", precisions[i]);
        check_case("general power", "1.75", "1.375", precisions[i]);
    }

    printf(
        "\nPBF pow RNDNA MPFR test: %s "
        "(%lu attempts, %lu failures)\n",
        failures ? "FAILED" : "PASSED",
        attempts, failures
    );

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

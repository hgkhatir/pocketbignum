#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <mpfr.h>
#include <stdio.h>

static int failures;

static void check_case(
    const char *name,
    int operation,
    const char *a_str,
    const char *b_str
)
{
    pbf_t a, b, result, expected;
    mpfr_t ma, mb, mr;
    int pbf_ret, mpfr_ret;
    int cmp;

    pbf_init2(a, 128);
    pbf_init2(b, 128);
    pbf_init2(result, 2);
    pbf_init2(expected, 2);

    mpfr_init2(ma, 128);
    mpfr_init2(mb, 128);
    mpfr_init2(mr, 2);

    if (pbf_set_str(a, a_str, 10, PBF_RNDN) != 0 ||
        pbf_set_str(b, b_str, 10, PBF_RNDN) != 0 ||
        mpfr_set_str(ma, a_str, 10, MPFR_RNDN) != 0 ||
        mpfr_set_str(mb, b_str, 10, MPFR_RNDN) != 0) {
        printf("FAIL %s: input conversion\n", name);
        failures++;
        goto cleanup;
    }

    if (operation == 0) {
        pbf_ret = pbf_add(result, a, b, PBF_RNDNA);
        mpfr_ret = mpfr_add(mr, ma, mb, MPFR_RNDA);
    } else {
        pbf_ret = pbf_mul(result, a, b, PBF_RNDNA);
        mpfr_ret = mpfr_mul(mr, ma, mb, MPFR_RNDA);
    }

    if (pbf_set_str(expected, "0", 10, PBF_RNDN) != 0) {
        printf("FAIL %s: initialization\n", name);
        failures++;
        goto cleanup;
    }

    /* Convert MPFR's exact rounded result to PocketBignum. */
    {
        char text[128];
        if (mpfr_snprintf(text, sizeof(text), "%.20Rg", mr) < 0 ||
            pbf_set_str(expected, text, 10, PBF_RNDN) != 0) {
            printf("FAIL %s: reference conversion\n", name);
            failures++;
            goto cleanup;
        }
    }

    cmp = pbf_cmp(result, expected);

    if (cmp != 0) {
        char pbf_text[128];
        char mpfr_text[128];
        pbf_exp_t pbf_exp;

        pbf_get_str(pbf_text, &pbf_exp, 10, 20, result, PBF_RNDN);
        mpfr_snprintf(mpfr_text, sizeof(mpfr_text), "%.20Rg", mr);

        printf(
            "FAIL %s: PBF=%s (exp=%ld), MPFR=%s, returns=%d/%d\n",
            name, pbf_text, (long)pbf_exp, mpfr_text,
            pbf_ret, mpfr_ret
        );
        failures++;
    } else {
        printf("PASS %s\n", name);
    }

cleanup:
    mpfr_clear(mr);
    mpfr_clear(mb);
    mpfr_clear(ma);
    pbf_clear(expected);
    pbf_clear(result);
    pbf_clear(b);
    pbf_clear(a);
}

int main(void)
{
    check_case("add +1.25", 0, "1", "0.25");
    check_case("add -1.25", 0, "-1", "-0.25");
    check_case("mul +1.25", 1, "2.5", "0.5");
    check_case("mul -1.25", 1, "-2.5", "0.5");

    printf("\nRNDNA arithmetic test: %s (%d failures)\n",
           failures ? "FAILED" : "PASSED", failures);

    return failures ? 1 : 0;
}

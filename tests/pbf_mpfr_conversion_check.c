#include <gmp.h>
#include <mpfr.h>
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);
    if (!digits) return -1;

    size_t len = strlen(digits);
    size_t ndigits = len;
    if (digits[0] == '-' || digits[0] == '+') ndigits--;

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

static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *digits = pbf_get_str(NULL, &e, 2,
                               (size_t)pbf_get_prec(src), src, PBF_RNDN);
    if (!digits) return -1;

    int ret = mpfr_set_str(dst, digits, 2, MPFR_RNDN);
    if (ret == 0) {
        size_t n = strlen(digits);
        if (digits[0] == '-' || digits[0] == '+') n--;
        long shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(digits);
    return ret;
}

int main(void)
{
    static const char *values[] = {
        "0", "1", "-1", "1.5", "-1.5",
        "0.1", "-0.1",
        "1.17549435082228750796873653722224568e-38",
        "1e-100", "-1e-100",
        "1e100", "-1e100",
        "3.14159265358979323846264338327950288419716939937510"
    };

    pbf_t p;
    mpfr_t original, recovered;
    unsigned failures = 0;

    pbf_init2(p, 320);
    mpfr_init2(original, 320);
    mpfr_init2(recovered, 320);

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        mpfr_set_str(original, values[i], 10, MPFR_RNDN);

        int a = mpfr_to_pbf(p, original);
        int b = a == 0 ? pbf_to_mpfr(recovered, p) : -1;
        int equal = b == 0 && mpfr_equal_p(original, recovered);

        printf("%-55s %s\n", values[i],
               equal ? "PASS" : "FAIL");

        if (!equal) failures++;
    }

    pbf_clear(p);
    mpfr_clear(original);
    mpfr_clear(recovered);

    printf("\nFailures: %u\n", failures);
    return failures ? 1 : 0;
}

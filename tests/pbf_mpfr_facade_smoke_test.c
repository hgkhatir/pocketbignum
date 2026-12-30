#define PBN_IMPLEMENTATION
#include "mpfr.h"

#include <stdio.h>

int main(void)
{
    mpfr_t x, y;

    mpfr_init2(x, 256);
    mpfr_init2(y, 256);

    /* Scaling operations */
    mpfr_set_si(x, 2, MPFR_RNDN);
    mpfr_mul_2si(y, x, 3, MPFR_RNDN);
    if (mpfr_cmp_si(y, 16) != 0) return 1;

    mpfr_mul_2ui(y, x, 2, MPFR_RNDN);
    if (mpfr_cmp_si(y, 8) != 0) return 2;

    mpfr_div_2ui(y, y, 1, MPFR_RNDN);
    if (mpfr_cmp_si(y, 4) != 0) return 3;

    /* Exponential and logarithm */
    mpfr_exp(y, x, MPFR_RNDN);
    if (mpfr_cmp_si(y, 7) <= 0) return 4;

    mpfr_log(y, y, MPFR_RNDN);
    if (mpfr_cmp_si(y, 1) <= 0 ||
        mpfr_cmp_si(y, 3) >= 0) return 5;

    mpfr_clear(x);
    mpfr_clear(y);

    puts("MPFR facade smoke test: PASS");
    return 0;
}

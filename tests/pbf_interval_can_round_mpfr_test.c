#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <stdio.h>

static int checks;
static int failures;

static void check_case(
    const char *name,
    const char *lo_s,
    const char *hi_s,
    mpfr_rnd_t mrnd,
    pbf_rnd_t prnd,
    int expected_certified
) {
    pbf_t lo, hi, result;
    mpfr_t mlo, mhi, rl, rh;
    int ternary = 99;
    int certified;
    int ok = 1;
    double got;

    pbf_init2(lo, 128);
    pbf_init2(hi, 128);
    pbf_init2(result, 53);

    mpfr_init2(mlo, 128);
    mpfr_init2(mhi, 128);
    mpfr_init2(rl, 53);
    mpfr_init2(rh, 53);

    pbf_set_str(lo, lo_s, 10, PBF_RNDN);
    pbf_set_str(hi, hi_s, 10, PBF_RNDN);

    /* Same precision and input strings: identical endpoint values. */
    mpfr_set_str(mlo, lo_s, 10, MPFR_RNDN);
    mpfr_set_str(mhi, hi_s, 10, MPFR_RNDN);

    certified = pbf_interval_can_round(
        result, lo, hi, prnd, &ternary
    );

    mpfr_set(rl, mlo, mrnd);
    mpfr_set(rh, mhi, mrnd);

    if (certified != expected_certified)
        ok = 0;

    if (certified) {
        int cmp_lo, cmp_hi;

        /* Both independently rounded endpoints must agree. */
        if (!mpfr_equal_p(rl, rh))
            ok = 0;

        got = pbf_get_d(result, PBF_RNDN);

        /* The 53-bit result is exactly representable as double here. */
        if (mpfr_cmp_d(rl, got) != 0)
            ok = 0;

        cmp_lo = mpfr_cmp(rl, mlo);
        cmp_hi = mpfr_cmp(rl, mhi);

        if (cmp_lo < 0 && ternary != -1)
            ok = 0;
        else if (cmp_hi > 0 && ternary != 1)
            ok = 0;
        else if (cmp_lo >= 0 && cmp_hi <= 0)
            ok = 0;
    }

    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s certified=%d ternary=%d\n",
               name, certified, ternary);
    }

    pbf_clear(lo);
    pbf_clear(hi);
    pbf_clear(result);

    mpfr_clear(mlo);
    mpfr_clear(mhi);
    mpfr_clear(rl);
    mpfr_clear(rh);
}

int main(void) {
    /* The rounded result is strictly above this interval. */
    check_case("nearest below", "1.1",
               "1.10000000000000000001",
               MPFR_RNDN, PBF_RNDN, 1);

    check_case("upward below", "1.1",
               "1.10000000000000000001",
               MPFR_RNDU, PBF_RNDU, 1);

    /* For positive inputs, toward-zero rounds below the interval. */
    check_case("toward zero below", "1.1",
               "1.10000000000000000001",
               MPFR_RNDZ, PBF_RNDZ, 1);

    check_case("downward below", "1.1",
               "1.10000000000000000001",
               MPFR_RNDD, PBF_RNDD, 1);

    check_case("away below", "1.1",
               "1.10000000000000000001",
               MPFR_RNDA, PBF_RNDA, 1);

    /* Exact representable point: ternary result is not certifiable. */
    check_case("exact point", "1.25", "1.25",
               MPFR_RNDN, PBF_RNDN, 0);

    /* A zero lower endpoint is valid; upward rounding is above it. */
    check_case("zero lower endpoint", "0", "0.00000000000000000001",
               MPFR_RNDU, PBF_RNDU, 0);

    printf("Interval certification checks: %d\n", checks);
    printf("Failures: %d\n", failures);

    return failures != 0;
}

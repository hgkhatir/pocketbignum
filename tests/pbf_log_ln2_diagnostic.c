#include <stdio.h>
#include <mpfr.h>

#define main pbf_log_combined_interval_original_main
#include "pbf_log_combined_interval_test.c"
#undef main

int main(void)
{
    const long wp = 352;
    const long terms = (wp + 2) / 3;

    pbf_t lo, hi, k, result_lo, result_hi;
    mpfr_t ref, p_lo, p_hi;

    pbf_init2(lo, wp);
    pbf_init2(hi, wp);
    pbf_init2(k, wp);
    pbf_init2(result_lo, wp);
    pbf_init2(result_hi, wp);

    mpfr_init2(ref, 2048);
    mpfr_init2(p_lo, 2048);
    mpfr_init2(p_hi, 2048);

    make_ln2_interval(lo, hi, terms);

    pbf_to_mpfr(p_lo, lo);
    pbf_to_mpfr(p_hi, hi);

    mpfr_const_log2(ref, MPFR_RNDN);

    printf("===== ln(2) interval =====\n");
    printf("PBF lower: ");
    mpfr_printf("%.100Rg\n", p_lo);
    printf("MPFR ln2:  ");
    mpfr_printf("%.100Rg\n", ref);
    printf("PBF upper: ");
    mpfr_printf("%.100Rg\n", p_hi);

    printf("Lower contains reference: %s\n",
        mpfr_cmp(p_lo, ref) <= 0 ? "yes" : "NO");
    printf("Upper contains reference: %s\n",
        mpfr_cmp(p_hi, ref) >= 0 ? "yes" : "NO");

    pbf_set_si(k, -500, PBF_RNDN);

    pbf_mul(result_lo, hi, k, PBF_RNDD);
    pbf_mul(result_hi, lo, k, PBF_RNDU);

    pbf_to_mpfr(p_lo, result_lo);
    pbf_to_mpfr(p_hi, result_hi);

    mpfr_mul_si(ref, ref, -500, MPFR_RNDN);

    printf("\n===== -500 * ln(2) interval =====\n");
    printf("PBF lower: ");
    mpfr_printf("%.100Rg\n", p_lo);
    printf("MPFR:      ");
    mpfr_printf("%.100Rg\n", ref);
    printf("PBF upper: ");
    mpfr_printf("%.100Rg\n", p_hi);

    printf("Lower contains reference: %s\n",
        mpfr_cmp(p_lo, ref) <= 0 ? "yes" : "NO");
    printf("Upper contains reference: %s\n",
        mpfr_cmp(p_hi, ref) >= 0 ? "yes" : "NO");

    mpfr_clear(ref);
    mpfr_clear(p_lo);
    mpfr_clear(p_hi);

    pbf_clear(lo);
    pbf_clear(hi);
    pbf_clear(k);
    pbf_clear(result_lo);
    pbf_clear(result_hi);

    return 0;
}

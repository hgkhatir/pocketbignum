#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>

static unsigned failures;

static int same_special_value(pbf_srcptr result, mpfr_srcptr reference)
{
    if (mpfr_nan_p(reference))
        return pbf_nan_p(result);

    if (mpfr_inf_p(reference))
        return pbf_inf_p(result) &&
               pbf_signbit(result) == mpfr_signbit(reference);

    if (mpfr_zero_p(reference))
        return pbf_zero_p(result) &&
               pbf_signbit(result) == mpfr_signbit(reference);

    return 0;
}

static void run_case(const char *name, pbf_srcptr input,
                     mpfr_srcptr mp_input)
{
    pbf_t result;
    mpfr_t reference;

    pbf_init2(result, 256);
    mpfr_init2(reference, 256);

    int pbf_tern = pbf_sqrt(result, input, PBF_RNDN);
    int mpfr_tern = mpfr_sqrt(reference, mp_input, MPFR_RNDN);

    int equal = same_special_value(result, reference);
    int ternary_equal = pbf_tern == mpfr_tern;

    if (!equal || !ternary_equal) {
        printf("FAIL %-24s class/sign=%d ternary(PBF=%d MPFR=%d)\n",
               name, equal, pbf_tern, mpfr_tern);
        failures++;
    } else {
        printf("PASS %s\n", name);
    }

    pbf_clear(result);
    mpfr_clear(reference);
}

int main(void)
{
    pbf_t input;
    mpfr_t mp_input;

    pbf_init2(input, 256);
    mpfr_init2(mp_input, 256);

    pbf_set_zero(input, 1);
    mpfr_set_zero(mp_input, 1);
    run_case("positive zero", input, mp_input);

    pbf_set_zero(input, -1);
    mpfr_set_zero(mp_input, -1);
    run_case("negative zero", input, mp_input);

    pbf_set_inf(input, 1);
    mpfr_set_inf(mp_input, 1);
    run_case("positive infinity", input, mp_input);

    pbf_set_inf(input, -1);
    mpfr_set_inf(mp_input, -1);
    run_case("negative infinity", input, mp_input);

    pbf_set_nan(input);
    mpfr_set_nan(mp_input);
    run_case("NaN", input, mp_input);

    pbf_set_si(input, -2, PBF_RNDN);
    mpfr_set_si(mp_input, -2, MPFR_RNDN);
    run_case("negative finite", input, mp_input);

    pbf_clear(input);
    mpfr_clear(mp_input);
    pbf_free_cache();

    printf("\nFailures: %u\n", failures);
    return failures ? 1 : 0;
}

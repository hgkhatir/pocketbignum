#include <stdio.h>
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define PREC 53

typedef struct {
    const char *name;
    pbf_rnd_t rnd;
    int positive_inf;
    int negative_inf;
} test_mode;

static const test_mode modes[] = {
    {"RNDN",  PBF_RNDN,  1, 1},
    {"RNDZ",  PBF_RNDZ,  0, 0},
    {"RNDA",  PBF_RNDA,  1, 1},
    {"RNDU",  PBF_RNDU,  1, 0},
    {"RNDD",  PBF_RNDD,  0, 1},
    {"RNDF",  PBF_RNDF,  1, 1},
    {"RNDNA", PBF_RNDNA, 1, 1}
};

static unsigned checks, failures;

static int sign_of(int x)
{
    return (x > 0) - (x < 0);
}

static void check_case(const test_mode *mode, int sign)
{
    pbf_t x, result;
    int tern;
    int expected_inf = sign > 0
        ? mode->positive_inf : mode->negative_inf;

    pbf_init2(x, PREC);
    pbf_init2(result, PREC);

    pbf_set_ui(x, 2, PBF_RNDN);
    if (sign < 0)
        pbf_neg(x, x, PBF_RNDN);

    /* 2^PBF_EMAX is beyond the finite exponent range. */
    tern = pbf_mul_2si(result, x, PBF_EMAX, mode->rnd);

    int is_inf = pbf_inf_p(result);
    int correct_value = is_inf == expected_inf &&
        pbf_signbit(result) == (sign < 0);

    int expected_ternary = expected_inf ? sign : -sign;
    int correct_ternary = sign_of(tern) == expected_ternary;

    checks++;

    if (!correct_value || !correct_ternary) {
        failures++;
        printf("FAIL mode=%s sign=%d inf=%d expected_inf=%d "
               "ternary=%d expected_ternary=%d\n",
               mode->name, sign, is_inf, expected_inf,
               tern, expected_ternary);
    }

    pbf_clear(x);
    pbf_clear(result);
}

int main(void)
{
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        check_case(&modes[i], 1);
        check_case(&modes[i], -1);
    }

    printf("Overflow rounding modes: checks=%u failures=%u\n",
           checks, failures);

    return failures ? 1 : 0;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>

typedef struct {
    const char *name;
    pbf_rnd_t rnd;
} test_mode;

static const test_mode modes[] = {
    {"RNDN",  PBF_RNDN},
    {"RNDZ",  PBF_RNDZ},
    {"RNDA",  PBF_RNDA},
    {"RNDU",  PBF_RNDU},
    {"RNDD",  PBF_RNDD},
    {"RNDNA", PBF_RNDNA}
};

static unsigned checks;
static unsigned failures;

static int is_min_subnormal(pbf_srcptr x)
{
    pbn_size n = PBF_NLIMBS(FPREC(x));

    if (pbf_zero_p(x) || FEXP(x) != PBF_EMIN)
        return 0;

    if (FPTR(x)[n - 1] != PBN_HIGHBIT)
        return 0;

    for (pbn_size i = 0; i + 1 < n; i++) {
        if (FPTR(x)[i] != 0)
            return 0;
    }

    return 1;
}

static int expected_min_subnormal(pbf_rnd_t rnd, int sign, int offset)
{
    switch (rnd) {
        case PBF_RNDN:  return offset > 0;
        case PBF_RNDZ:  return 0;
        case PBF_RNDA:  return 1;
        case PBF_RNDU:  return sign > 0;
        case PBF_RNDD:  return sign < 0;
        case PBF_RNDNA: return offset >= 0;
        default:        return 0;
    }
}

static void check_case(
    const char *name,
    int sign,
    int offset,
    const test_mode *mode
)
{
    pbf_t x, delta, result;
    int ternary;
    int expected_min;
    int expected_ternary;
    int value_ok;
    int sign_ok;

    pbf_init2(x, 1024);
    pbf_init2(delta, 1024);
    pbf_init2(result, 53);

    pbf_set_ui(x, 1, PBF_RNDN);
    pbf_set_ui_2exp(delta, 1, -512, PBF_RNDN);

    if (offset < 0)
        pbf_sub(x, x, delta, PBF_RNDN);
    else if (offset > 0)
        pbf_add(x, x, delta, PBF_RNDN);

    if (sign < 0)
        pbf_neg(x, x, PBF_RNDN);

    ternary = pbf_mul_2si(
        result, x, PBF_EMIN - 2, mode->rnd
    );

    expected_min = expected_min_subnormal(mode->rnd, sign, offset);

    /*
     * Ternary sign:
     *   zero result: exact value lies beyond rounded result;
     *   min result below/equal midpoint: rounded magnitude is larger;
     *   min result above midpoint: rounded magnitude is smaller.
     */
    if (!expected_min)
        expected_ternary = -sign;
    else if (offset > 0)
        expected_ternary = sign;
    else
        expected_ternary = sign;

    value_ok = expected_min
        ? is_min_subnormal(result)
        : pbf_zero_p(result);

    sign_ok = pbf_signbit(result) == (sign < 0);

    checks++;

    if (!value_ok || !sign_ok || ternary != expected_ternary) {
        failures++;
        printf(
            "FAIL %-16s sign=%d offset=%+d mode=%-5s "
            "value_ok=%d sign_ok=%d ternary=%d expected=%d\n",
            name, sign, offset, mode->name,
            value_ok, sign_ok, ternary, expected_ternary
        );
    }

    pbf_clear(result);
    pbf_clear(delta);
    pbf_clear(x);
}

int main(void)
{
    for (int sign = 1; sign >= -1; sign -= 2) {
        for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); m++) {
            check_case("below midpoint", sign, -1, &modes[m]);
            check_case("exact midpoint", sign,  0, &modes[m]);
            check_case("above midpoint", sign,  1, &modes[m]);
        }
    }

    printf(
        "\nUnderflow rounding modes: %s (%u checks, %u failures)\n",
        failures ? "FAILED" : "PASSED",
        checks, failures
    );

    return failures ? 1 : 0;
}

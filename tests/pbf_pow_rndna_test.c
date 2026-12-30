#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>

static int failures;

static void check_case(
    const char *name,
    pbf_rnd_t rnd,
    const char *expected_text,
    int expected_ternary
) {
    pbf_t x, y, result, expected;
    int ternary;

    pbf_init2(x, 128);
    pbf_init2(y, 128);
    pbf_init2(result, 4);
    pbf_init2(expected, 4);

    if (pbf_set_str(x, "1.12890625", 10, PBF_RNDN) != 0 ||
        pbf_set_str(y, "0.5", 10, PBF_RNDN) != 0 ||
        pbf_set_str(expected, expected_text, 10, PBF_RNDN) != 0) {
        printf("FAIL %s: input conversion\n", name);
        failures++;
        goto cleanup;
    }

    ternary = pbf_pow(result, x, y, rnd);

    if (pbf_cmp(result, expected) != 0 ||
        ternary != expected_ternary) {
        char actual[128];
        pbf_exp_t exp;

        pbf_get_str(actual, &exp, 10, 20, result, PBF_RNDN);

        printf(
            "FAIL %s: result=%s exp=%ld ternary=%d "
            "expected=%s ternary=%d\n",
            name, actual, (long)exp, ternary,
            expected_text, expected_ternary
        );
        failures++;
    } else {
        printf("PASS %s\n", name);
    }

cleanup:
    pbf_clear(expected);
    pbf_clear(result);
    pbf_clear(y);
    pbf_clear(x);
}

int main(void)
{
    check_case("pow exact tie RNDN", PBF_RNDN, "1", -1);
    check_case("pow exact tie RNDNA", PBF_RNDNA, "1.125", 1);

    printf(
        "\nPBF pow RNDNA test: %s (%d failures)\n",
        failures ? "FAILED" : "PASSED",
        failures
    );

    return failures ? 1 : 0;
}

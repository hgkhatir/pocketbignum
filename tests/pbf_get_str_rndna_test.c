#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check_case(
    const char *name, int base, long numerator, long denominator_exp,
    const char *expected, pbf_exp_t expected_exp
) {
    pbf_t x;
    pbf_exp_t exp = 0;
    char buffer[8];
    char *actual;

    pbf_init2(x, 128);
    pbf_set_si_2exp(x, numerator, -denominator_exp, PBF_RNDN);

    actual = pbf_get_str(buffer, &exp, base, 1, x, PBF_RNDNA);

    if (!actual || strcmp(actual, expected) != 0 || exp != expected_exp) {
        printf(
            "FAIL: %s: expected \"%s\" exp=%ld, got \"%s\" exp=%ld\n",
            name, expected, expected_exp,
            actual ? actual : "(null)", exp
        );
        failures++;
    }


    pbf_clear(x);
}

int main(void) {
    /*
     * Base 10: 1.5 is halfway between 1 and 2
     * when one significant digit is requested.
     */
    check_case("base 10 positive tie", 10, 3, 1, "2", 1);
    check_case("base 10 negative tie", 10, -3, 1, "-2", 1);

    /*
     * Base 3: 2 is halfway between 1*3 and 2*3
     * at one significant digit.
     */
    check_case("base 3 positive tie", 3, 2, 0, "2", 1);
    check_case("base 3 negative tie", 3, -2, 0, "-2", 1);
    check_case("base 10 positive below tie", 10, 11, 3, "1", 1);
    check_case("base 10 positive above tie", 10, 13, 3, "2", 1);
    check_case("base 10 negative below tie", 10, -11, 3, "-1", 1);
    check_case("base 10 negative above tie", 10, -13, 3, "-2", 1);

    if (failures) {
        printf("pbf_get_str RNDNA: %d failure(s)\n", failures);
        return 1;
    }

    printf("pbf_get_str RNDNA: all tests passed\n");
    return 0;
}

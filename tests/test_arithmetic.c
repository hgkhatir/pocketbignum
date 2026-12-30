#include <stdio.h>
#include <stdlib.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static unsigned failures;
static unsigned checks;

#define CHECK(cond, msg) do {                                      \
    checks++;                                                       \
    if (!(cond)) {                                                  \
        failures++;                                                 \
        printf("FAIL: %s (line %d)\n", msg, __LINE__);              \
    }                                                               \
} while (0)

static void test_basic_arithmetic(void)
{
    pbf_t a, b, r;
    pbf_init2(a, 256);
    pbf_init2(b, 256);
    pbf_init2(r, 256);

    pbf_set_si(a, 17, PBF_RNDN);
    pbf_set_si(b, 5, PBF_RNDN);

    pbf_add(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, 22) == 0, "17 + 5 = 22");

    pbf_sub(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, 12) == 0, "17 - 5 = 12");

    pbf_mul(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, 85) == 0, "17 * 5 = 85");

    pbf_set_si(a, 16, PBF_RNDN);
    pbf_set_si(b, 4, PBF_RNDN);
    pbf_div(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, 4) == 0, "16 / 4 = 4");

    pbf_set_si(a, -16, PBF_RNDN);
    pbf_set_si(b, 4, PBF_RNDN);

    pbf_add(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, -12) == 0, "-16 + 4 = -12");

    pbf_mul(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, -64) == 0, "-16 * 4 = -64");

    pbf_div(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, -4) == 0, "-16 / 4 = -4");

    pbf_clear(r);
    pbf_clear(b);
    pbf_clear(a);
}

static void test_aliasing(void)
{
    pbf_t a, b;
    pbf_init2(a, 256);
    pbf_init2(b, 256);

    pbf_set_si(a, 17, PBF_RNDN);
    pbf_set_si(b, 5, PBF_RNDN);

    pbf_add(a, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(a, 22) == 0, "addition with r == a");

    pbf_set_si(a, 17, PBF_RNDN);
    pbf_sub(b, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(b, 12) == 0, "subtraction with r == b");

    pbf_set_si(a, 17, PBF_RNDN);
    pbf_set_si(b, 5, PBF_RNDN);
    pbf_mul(a, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(a, 85) == 0, "multiplication with r == a");

    pbf_set_si(a, 16, PBF_RNDN);
    pbf_set_si(b, 4, PBF_RNDN);
    pbf_div(b, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(b, 4) == 0, "division with r == b (16 / 4)");

    pbf_clear(b);
    pbf_clear(a);
}

static void test_special_values(void)
{
    pbf_t a, b, r;
    pbf_init2(a, 128);
    pbf_init2(b, 128);
    pbf_init2(r, 128);

    pbf_set_zero(a, 1);
    pbf_set_si(b, 7, PBF_RNDN);

    pbf_add(r, a, b, PBF_RNDN);
    CHECK(pbf_cmp_si(r, 7) == 0, "zero + finite");

    pbf_mul(r, a, b, PBF_RNDN);
    CHECK(pbf_zero_p(r), "zero * finite is zero");

    pbf_set_inf(a, 1);
    pbf_add(r, a, b, PBF_RNDN);
    CHECK(pbf_inf_p(r) && !pbf_signbit(r), "+inf + finite");

    pbf_set_inf(b, -1);
    pbf_add(r, a, b, PBF_RNDN);
    CHECK(pbf_nan_p(r), "+inf + -inf is NaN");

    pbf_set_zero(a, 1);
    pbf_set_zero(b, -1);
    pbf_div(r, a, b, PBF_RNDN);
    CHECK(pbf_nan_p(r), "zero / zero is NaN");

    pbf_set_si(a, 1, PBF_RNDN);
    pbf_set_zero(b, 1);
    pbf_div(r, a, b, PBF_RNDN);
    CHECK(pbf_inf_p(r) && !pbf_signbit(r), "positive finite / +zero");

    pbf_clear(r);
    pbf_clear(b);
    pbf_clear(a);
}

int main(void)
{
    printf("===== PocketBignum arithmetic tests =====\n");

    test_basic_arithmetic();
    test_aliasing();
    test_special_values();

    printf("\nChecks: %u\nFailures: %u\n",
           checks, failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

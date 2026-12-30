#include <stdio.h>
#include <limits.h>
#include <stdint.h>
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int checks, failures;

#define CHECK(name, condition) do { \
    ++checks; \
    if (!(condition)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", name); \
    } \
} while (0)

static void check_value(
    pbf_t x, unsigned long magnitude, long exponent,
    long expected, const char *name)
{
    long result = 1234567;
    int rc;

    rc = pbf_set_ui_2exp(x, magnitude, exponent, PBF_RNDN);
    CHECK("set input", rc == 0);
    if (rc != 0)
        return;

    rc = pbf_exp2_view_get_si_rndn(pbf_view_of(x), &result);
    CHECK(name, rc == 0 && result == expected);
}

static void check_signed(
    pbf_t x, long value, long exponent,
    long expected, const char *name)
{
    long result = 1234567;
    int rc;

    rc = pbf_set_si_2exp(x, value, exponent, PBF_RNDN);
    CHECK("set signed input", rc == 0);
    if (rc != 0)
        return;

    rc = pbf_exp2_view_get_si_rndn(pbf_view_of(x), &result);
    CHECK(name, rc == 0 && result == expected);
}

int main(void)
{
    pbf_t x;
    long result;
    int rc;
    pbf_view v;
    pbn_limb one = 1;

    pbf_init2(x, 128);

    check_value(x, 5, -1, 2, "2.5 rounds to even 2");
    check_value(x, 7, -1, 4, "3.5 rounds to even 4");
    check_signed(x, -5, -1, -2, "-2.5 rounds to even -2");
    check_signed(x, -7, -1, -4, "-3.5 rounds to even -4");

    check_value(x, 13, -2, 3, "3.25 rounds to 3");
    check_signed(x, -13, -2, -3, "-3.25 rounds to -3");
    check_value(x, 3, -1, 2, "1.5 rounds to even 2");
    check_signed(x, -3, -1, -2, "-1.5 rounds to even -2");

    check_value(x, 1, -1, 0, "0.5 rounds to zero");
    check_signed(x, -1, -1, 0, "-0.5 rounds to zero");
    check_value(x, 3, -2, 1, "0.75 rounds to 1");
    check_signed(x, -3, -2, -1, "-0.75 rounds to -1");

    check_signed(x, LONG_MAX, 0, LONG_MAX, "LONG_MAX");
    check_signed(x, LONG_MIN, 0, LONG_MIN, "LONG_MIN");

    /* Positive value just beyond LONG_MAX. */
    rc = pbf_set_ui_2exp(
        x, (unsigned long)LONG_MAX + 1UL, 0, PBF_RNDN);
    CHECK("set LONG_MAX+1", rc == 0);
    if (rc == 0) {
        result = 1234567;
        rc = pbf_exp2_view_get_si_rndn(pbf_view_of(x), &result);
        CHECK("reject LONG_MAX+1", rc == -1 && result == 1234567);
    }

    /* Negative value just beyond LONG_MIN. */
        rc = pbf_set_ui_2exp(
            x, (unsigned long)LONG_MAX + 1UL, 0, PBF_RNDN);
        CHECK("set LONG_MIN magnitude", rc == 0);
        if (rc == 0) {
            rc = pbf_neg(x, x,PBF_RNDN);
            CHECK("negate LONG_MIN magnitude", rc == 0);
            if (rc == 0) {
                result = 1234567;
                rc = pbf_exp2_view_get_si_rndn(pbf_view_of(x), &result);
                CHECK("accept LONG_MIN", rc == 0 && result == LONG_MIN);
            }
        }

    /* A normalized mantissa with an extreme negative exponent. */
    v.cls = PBF_C_NUM;
    v.sign = 1;
    v.mp = &one;
    v.mn = 1;
    v.e = LONG_MIN;
    v.ex = 1;

    result = 1234567;
    rc = pbf_exp2_view_get_si_rndn(v, &result);
    CHECK("LONG_MIN exponent rounds to zero",
          rc == 0 && result == 0);

    pbf_clear(x);

    printf("checks=%d failures=%d\n", checks, failures);
    return failures != 0;
}

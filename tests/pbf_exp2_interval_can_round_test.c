#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int checks;
static int failures;

static void check(int ok, const char *name)
{
    ++checks;
    if (!ok) {
        ++failures;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static int set_dyadic(pbf_ptr x, unsigned long n, long e)
{
    return pbf_set_ui_2exp(x, n, e, PBF_RNDN) == 0;
}

/* Both endpoints are strictly below the nearest-rounding midpoint 5/4. */
static void set_below_interval(pbf_ptr lo, pbf_ptr hi)
{
    check(set_dyadic(lo, 9, -3), "below interval lower");
    check(set_dyadic(hi, 19, -4), "below interval upper");
}

/* Both endpoints are strictly above the nearest-rounding midpoint 5/4. */
static void set_above_interval(pbf_ptr lo, pbf_ptr hi)
{
    check(set_dyadic(lo, 21, -4), "above interval lower");
    check(set_dyadic(hi, 11, -3), "above interval upper");
}

static void run_certified_case(
    pbf_rnd_t rnd,
    int expected_ternary,
    int above,
    const char *name)
{
    pbf_t r, lo, hi;
    int ternary = 77;
    int rc;

    pbf_init2(r, 2);
    pbf_init2(lo, 8);
    pbf_init2(hi, 8);

    if (above)
        set_above_interval(lo, hi);
    else
        set_below_interval(lo, hi);

    rc = pbf_exp_interval_can_round(r, lo, hi, rnd, &ternary);

    check(rc == 1, name);

    if (rc == 1) {
        check(ternary == expected_ternary,
              "certified ternary direction");

        if (expected_ternary < 0)
            check(pbf_cmp(r, lo) <= 0,
                  "rounded result is below interval");
        else
            check(pbf_cmp(r, hi) >= 0,
                  "rounded result is above interval");
    }

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(r);
}

static void run_faithful_case(int above)
{
    pbf_t r, lo, hi;
    int ternary = 77;
    int rc;

    pbf_init2(r, 2);
    pbf_init2(lo, 8);
    pbf_init2(hi, 8);

    if (above)
        set_above_interval(lo, hi);
    else
        set_below_interval(lo, hi);

    rc = pbf_exp_interval_can_round(r, lo, hi, PBF_RNDF, &ternary);

    check(rc == 0 || rc == 1,
          "faithful rounding returns valid certification status");

    if (rc == 1) {
        check(ternary == -1 || ternary == 1,
              "faithful rounding ternary direction");

        if (ternary < 0)
            check(pbf_cmp(r, lo) <= 0,
                  "faithful result below interval");
        else
            check(pbf_cmp(r, hi) >= 0,
                  "faithful result above interval");
    }

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(r);
}

static void run_uncertified_case(
    unsigned long lower,
    long lower_exp,
    unsigned long upper,
    long upper_exp,
    pbf_rnd_t rnd,
    const char *name)
{
    pbf_t r, lo, hi;
    int ternary = 77;
    int rc;

    pbf_init2(r, 2);
    pbf_init2(lo, 8);
    pbf_init2(hi, 8);

    check(set_dyadic(r, 2, 0), "uncertified sentinel");
    check(set_dyadic(lo, lower, lower_exp), "uncertified lower");
    check(set_dyadic(hi, upper, upper_exp), "uncertified upper");

    rc = pbf_exp_interval_can_round(r, lo, hi, rnd, &ternary);

    check(rc == 0, name);
    check(pbf_cmp_ui(r, 2) == 0,
          "uncertified destination unchanged");
    check(ternary == 77,
          "uncertified ternary unchanged");

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(r);
}

static void test_rounding_modes(void)
{
    /* Lower interval: (9/8, 19/16), entirely below 5/4. */
    run_certified_case(PBF_RNDN,  -1, 0, "RNDN below");
    run_certified_case(PBF_RNDNA, -1, 0, "RNDNA below");
    run_certified_case(PBF_RNDD,  -1, 0, "RNDD below");
    run_certified_case(PBF_RNDU,   1, 0, "RNDU below");
    run_certified_case(PBF_RNDZ,  -1, 0, "RNDZ below");
    run_certified_case(PBF_RNDA,   1, 0, "RNDA below");

    /* Upper interval: (21/16, 11/8), entirely above 5/4. */
    run_certified_case(PBF_RNDN,   1, 1, "RNDN above");
    run_certified_case(PBF_RNDNA,  1, 1, "RNDNA above");
    run_certified_case(PBF_RNDD,  -1, 1, "RNDD above");
    run_certified_case(PBF_RNDU,   1, 1, "RNDU above");
    run_certified_case(PBF_RNDZ,  -1, 1, "RNDZ above");
    run_certified_case(PBF_RNDA,   1, 1, "RNDA above");

    run_faithful_case(0);
    run_faithful_case(1);
}

static void test_uncertified_intervals(void)
{
    /* The interval straddles the nearest-rounding midpoint 5/4. */
    run_uncertified_case(
        19, -4, 21, -4,
        PBF_RNDN,
        "different rounded endpoints");

    /* Both endpoints round to 1, but 1 lies inside this interval. */
    run_uncertified_case(
        15, -4, 17, -4,
        PBF_RNDN,
        "rounded value inside interval");
}

static void test_zero_lower_endpoint(void)
{
    pbf_t r, lo, hi;
    int ternary = 77;
    int rc;

    pbf_init2(r, 2);
    pbf_init2(lo, 8);
    pbf_init2(hi, 8);

    check(set_dyadic(r, 2, 0), "zero interval sentinel");
    pbf_set_zero(lo, 1);

    check(
        pbf_set_ui_2exp(hi, 1, PBF_EMIN - 1, PBF_RNDN) == 0,
        "set smallest positive upper endpoint"
    );

    rc = pbf_exp_interval_can_round(
        r, lo, hi, PBF_RNDU, &ternary
    );

    check(rc == 0, "zero lower interval conservatively uncertified");
    check(pbf_cmp_ui(r, 2) == 0,
          "uncertified zero interval preserves destination");
    check(ternary == 77,
          "uncertified zero interval preserves ternary");

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(r);
}

static void test_invalid_intervals(void)
{
    pbf_t r, lo, hi;
    int ternary = 77;
    int rc;

    pbf_init2(r, 2);
    pbf_init2(lo, 8);
    pbf_init2(hi, 8);

    check(set_dyadic(r, 2, 0), "invalid sentinel");
    check(set_dyadic(lo, 1, 0), "invalid lower");
    check(set_dyadic(hi, 1, 0), "invalid equal upper");

    rc = pbf_exp_interval_can_round(
        r, lo, hi, PBF_RNDN, &ternary
    );

    check(rc == 0, "equal endpoints rejected");
    check(pbf_cmp_ui(r, 2) == 0,
          "equal interval leaves destination unchanged");
    check(ternary == 77,
          "equal interval leaves ternary unchanged");

    check(set_dyadic(lo, 2, 0), "reversed lower");
    check(set_dyadic(hi, 1, 0), "reversed upper");

    rc = pbf_exp_interval_can_round(
        r, lo, hi, PBF_RNDN, &ternary
    );

    check(rc == 0, "reversed interval rejected");

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(r);
}

int main(void)
{
    test_rounding_modes();
    test_uncertified_intervals();
    test_zero_lower_endpoint();
    test_invalid_intervals();

    printf("checks=%d failures=%d limbs=%d\n",
           checks, failures, PBN_B);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

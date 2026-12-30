#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>

static unsigned checks;
static unsigned failures;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

static void test_single_lifecycle(void)
{
    pbf_t p;
    mpfr_t m;

    mpfr_init2(m, 127);
    pbf_init2(p, 127);

    CHECK(pbf_get_prec(p) == mpfr_get_prec(m),
          "single initialization precision");

    CHECK(pbf_sgn(p) == mpfr_zero_p(m),
          "single initialization starts at zero");

    pbf_set_si(p, -1234567, PBF_RNDN);
    mpfr_set_si(m, -1234567, MPFR_RNDN);

    CHECK(pbf_get_si(p, PBF_RNDZ) == mpfr_get_si(m, MPFR_RNDZ),
          "single value matches MPFR");
    CHECK(mpfr_cmp_si(m, -1234567) == 0, "MPFR reference value");

    pbf_clear(p);
    mpfr_clear(m);

    /* Reinitialize after cleanup. */
    pbf_init2(p, 127);
    CHECK(pbf_get_prec(p) == 127, "reinitialization precision");
    CHECK(pbf_sgn(p) == 0, "reinitialized value is zero");
    pbf_clear(p);
}

static void test_multiple_lifecycle(void)
{
    pbf_t p0, p1, p2;
    mpfr_t m0, m1, m2;

    pbf_inits2(193, p0, p1, p2, (pbf_ptr)NULL);
    mpfr_inits2(193, m0, m1, m2, (mpfr_ptr)NULL);

    CHECK(pbf_get_prec(p0) == 193, "first inits2 precision");
    CHECK(pbf_get_prec(p1) == 193, "second inits2 precision");
    CHECK(pbf_get_prec(p2) == 193, "third inits2 precision");

    CHECK(pbf_sgn(p0) == 0, "first inits2 value");
    CHECK(pbf_sgn(p1) == 0, "second inits2 value");
    CHECK(pbf_sgn(p2) == 0, "third inits2 value");

    pbf_set_ui(p0, 11, PBF_RNDN);
    pbf_set_si(p1, -22, PBF_RNDN);
    pbf_set_ui(p2, 33, PBF_RNDN);

    mpfr_set_ui(m0, 11, MPFR_RNDN);
    mpfr_set_si(m1, -22, MPFR_RNDN);
    mpfr_set_ui(m2, 33, MPFR_RNDN);

    CHECK(pbf_get_si(p0, PBF_RNDZ) == mpfr_get_si(m0, MPFR_RNDZ),
          "first object matches MPFR");
    CHECK(pbf_get_si(p1, PBF_RNDZ) == mpfr_get_si(m1, MPFR_RNDZ),
          "second object matches MPFR");
    CHECK(pbf_get_si(p2, PBF_RNDZ) == mpfr_get_si(m2, MPFR_RNDZ),
          "third object matches MPFR");

    pbf_clears(p0, p1, p2, (pbf_ptr)NULL);
    mpfr_clears(m0, m1, m2, (mpfr_ptr)NULL);
}

static void test_default_precision(void)
{
    pbf_t p;
    pbf_prec_t old = pbf_get_default_prec();

    pbf_set_default_prec(211);
    pbf_init(p);

    CHECK(pbf_get_prec(p) == 211, "default precision initialization");

    pbf_clear(p);
    pbf_set_default_prec(old);
}

static void test_repeated_clear(void)
{
    pbf_t p;

    pbf_init2(p, 97);
    pbf_clear(p);
    pbf_clear(p);

    /* Reinitialization after repeated clear. */
    pbf_init2(p, 97);
    CHECK(pbf_get_prec(p) == 97, "reinitialize after repeated clear");
    pbf_clear(p);
}

int main(void)
{
    test_single_lifecycle();
    test_multiple_lifecycle();
    test_default_precision();
    test_repeated_clear();

    printf("Checks: %u\n", checks);
    printf("Failures: %u\n", failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

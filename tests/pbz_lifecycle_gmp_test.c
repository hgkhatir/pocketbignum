
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
static unsigned failures;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

static int equal_value(pbz_srcptr a, mpz_srcptr b)
{
    char p[4096], g[4096];

    if (!pbz_get_str(p, 16, a) || !mpz_get_str(g, 16, b))
        return 0;

    return strcmp(p, g) == 0;
}

static void test_single_lifecycle(void)
{
    pbz_t p;
    mpz_t g;

    pbz_init(p);
    mpz_init(g);

    CHECK(pbz_sgn(p) == 0, "initialized PBZ is zero");
    CHECK(mpz_sgn(g) == 0, "initialized GMP is zero");
    CHECK(equal_value(p, g), "initial values match");

    pbz_set_str(p, "123456789012345678901234567890", 10);
    mpz_set_str(g, "123456789012345678901234567890", 10);

    CHECK(equal_value(p, g), "allocated values match");

    pbz_clear(p);
    mpz_clear(g);

    pbz_init(p);
    mpz_init(g);

    CHECK(pbz_sgn(p) == 0, "reinitialized PBZ is zero");
    CHECK(equal_value(p, g), "reinitialized values match");

    pbz_clear(p);
    mpz_clear(g);
}

static void test_repeated_clear(void)
{
    pbz_t p;
    mpz_t g;

    pbz_init(p);
    mpz_init(g);

    pbz_set_str(p, "-987654321098765432109876543210", 10);
    mpz_set_str(g, "-987654321098765432109876543210", 10);

    CHECK(equal_value(p, g), "pre-clear values match");

    pbz_clear(p);
    pbz_clear(p);

    mpz_clear(g);

    /* Reinitialize after repeated clear before final cleanup. */
    pbz_init(p);
    CHECK(pbz_sgn(p) == 0, "reinitialized after repeated clear");

    pbz_clear(p);
}

static void test_multiple_lifecycle(void)
{
    pbz_t p0, p1, p2;
    mpz_t g0, g1, g2;

    pbz_inits(p0, p1, p2, (pbz_ptr)0);
    mpz_inits(g0, g1, g2, NULL);

    CHECK(pbz_sgn(p0) == 0, "first initialized object");
    CHECK(pbz_sgn(p1) == 0, "second initialized object");
    CHECK(pbz_sgn(p2) == 0, "third initialized object");

    pbz_set_ui(p0, 1);
    pbz_set_ui(p1, 2);
    pbz_set_ui(p2, 3);

    mpz_set_ui(g0, 1);
    mpz_set_ui(g1, 2);
    mpz_set_ui(g2, 3);

    CHECK(equal_value(p0, g0), "first object value");
    CHECK(equal_value(p1, g1), "second object value");
    CHECK(equal_value(p2, g2), "third object value");

    pbz_clears(p0, p1, p2, (pbz_ptr)0);
    mpz_clears(g0, g1, g2, NULL);
}

static void test_init2(void)
{
    static const pbn_bitcnt bits[] = {
        0, 1, 2, 31, 32, 33, 63, 64, 65,
        127, 128, 129, 255, 256, 257, 1024, 4096
    };

    for (size_t i = 0; i < sizeof(bits) / sizeof(bits[0]); ++i) {
        pbz_t p;
        mpz_t g;

        pbz_init2(p, bits[i]);
        mpz_init2(g, bits[i]);

        CHECK(pbz_sgn(p) == 0, "init2 PBZ starts at zero");
        CHECK(equal_value(p, g), "init2 values match");

        pbz_set_ui(p, 1);
        mpz_set_ui(g, 1);

        CHECK(equal_value(p, g), "init2 assignment");

        pbz_clear(p);
        mpz_clear(g);
    }
}

static void test_inits2(void)
{
    pbz_t unused; /* Keep this test independent of GMP integer lifecycle. */
    pbf_t p0, p1, p2;

    (void)unused;

    pbf_inits2(257, p0, p1, p2, (pbf_ptr)0);

    CHECK(pbf_get_prec(p0) == 257, "inits2 first precision");
    CHECK(pbf_get_prec(p1) == 257, "inits2 second precision");
    CHECK(pbf_get_prec(p2) == 257, "inits2 third precision");

    CHECK(pbf_sgn(p0) == 0, "inits2 first starts at zero");
    CHECK(pbf_sgn(p1) == 0, "inits2 second starts at zero");
    CHECK(pbf_sgn(p2) == 0, "inits2 third starts at zero");

    pbf_clears(p0, p1, p2, (pbf_ptr)0);
}

int main(void)
{
    test_single_lifecycle();
    test_repeated_clear();
    test_multiple_lifecycle();
    test_init2();
    test_inits2();

    printf("Checks: %u\n", checks);
    printf("Failures: %u\n", failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

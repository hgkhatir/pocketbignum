#include <stdio.h>
#include <stdlib.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int checks;
static int failures;

static void check(int ok, const char *name)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL: %s\n", name);
    }
}

static void check_mode(
    pbf_t x, pbf_rnd_t rnd,
    int expect_min, const char *name
) {
    int rc = pbf_set_ui_2exp(
        x, 1, PBF_EMIN - 2, rnd
    );

    check(rc == (expect_min ? 1 : -1), name);

    if (expect_min)
        check(pbf_cmp_ui(x, 0) > 0,
              "midpoint rounded to minimum positive");
    else
        check(pbf_cmp_ui(x, 0) == 0,
              "midpoint rounded to zero");
}

int main(void)
{
    pbf_t x;
    int rc;

    pbf_init2(x, 53);

    /* Exact minimum positive finite value. */
    rc = pbf_set_ui_2exp(
        x, 1, PBF_EMIN - 1, PBF_RNDN
    );
    check(rc == 0, "minimum positive construction");
    check(pbf_cmp_ui(x, 0) > 0,
          "minimum positive is nonzero");

    /* Exact halfway point: 2^(EMIN-2). */
    check_mode(x, PBF_RNDN,  0, "RNDN midpoint");
    check_mode(x, PBF_RNDNA, 1, "RNDNA midpoint");
    check_mode(x, PBF_RNDD,  0, "RNDD midpoint");
    check_mode(x, PBF_RNDU,  1, "RNDU midpoint");
    check_mode(x, PBF_RNDZ,  0, "RNDZ midpoint");
    check_mode(x, PBF_RNDA,  1, "RNDA midpoint");

    pbf_clear(x);

    printf("checks=%d failures=%d limbs=%d\n",
           checks, failures, PBN_B);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

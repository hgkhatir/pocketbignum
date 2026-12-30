#include <stdio.h>
#include <stdlib.h>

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

static void check_valid_interval(
    pbf_srcptr lo,
    pbf_srcptr hi,
    const char *name
)
{
    check(pbf_cmp(lo, hi) <= 0, name);
}

static void run_case(pbf_prec_t prec)
{
    pbf_t a, half, delta, lo, hi;
    int rc;

    pbf_init2(a, prec);
    pbf_init2(half, prec);
    pbf_init2(delta, prec);
    pbf_init2(lo, prec);
    pbf_init2(hi, prec);



    /* 1. Zero: exp(0) must be exactly [1, 1]. */
    pbf_set_zero(a, 1);

    /* Zero input: exp(0) = 1, so the interval is exactly [1, 1]. */
    rc = pbf_exp_taylor_interval(lo, hi, a);
    check(rc == 0, "zero input accepted");

    if (rc == 0) {
        check(pbf_cmp_ui(lo, 1) == 0,
              "zero lower equals 1");
        check(pbf_cmp_ui(hi, 1) == 0,
              "zero upper equals 1");
    }

    /* 2. Small positive input: 2^-1000. */
    rc = pbf_set_ui_2exp(a, 1, -1000, PBF_RNDN);
    check(rc == 0, "construct 2^-1000 exactly");

    if (rc == 0) {
        rc = pbf_exp_taylor_interval(lo, hi, a);
        check(rc == 0, "2^-1000 accepted");

        if (rc == 0) {
            check(pbf_cmp_ui(lo, 1) >= 0,
                  "small input lower >= 1");
            check_valid_interval(lo, hi,
                                 "small input interval ordered");
        }
    }

    /* Smallest positive representable input. */
    rc = pbf_set_ui_2exp(a, 1, PBF_EMIN - 1, PBF_RNDN);
    check(rc == 0, "construct smallest positive input");

    if (rc == 0) {
        check(pbf_cmp_ui(a, 0) > 0,
              "smallest positive input is nonzero");

        rc = pbf_exp_taylor_interval(lo, hi, a);
        check(rc == 0, "smallest positive Taylor input accepted");

        if (rc == 0) {
            check(pbf_cmp_ui(lo, 1) == 0,
                  "smallest input lower endpoint equals 1");
            check(pbf_cmp_ui(hi, 1) > 0,
                  "smallest input upper endpoint exceeds 1");
            check_valid_interval(lo, hi,
                                 "smallest input interval ordered");
        }
    }

    check(pbf_cmp_ui(lo, 1) == 0,
          "smallest input lower endpoint equals 1");

    check(pbf_cmp_ui(hi, 1) > 0,
          "smallest input upper endpoint exceeds 1");

    check_valid_interval(lo, hi,
                         "smallest input interval ordered");

    /* 3. Construct exactly 1/2. */
    rc = pbf_set_ui_2exp(half, 1, -1, PBF_RNDN);
    check(rc == 0, "construct 1/2 exactly");

    if (rc == 0) {
        rc = pbf_exp_taylor_interval(lo, hi, half);
        check(rc == 0, "exact 1/2 accepted");

        if (rc == 0)
            check_valid_interval(lo, hi, "1/2 interval ordered");
    }

    /*
     * 4. Immediately below 1/2:
     *    1/2 - 2^-(prec+1).
     */
    rc = pbf_set_ui_2exp(
        delta, 1, -(long)(prec + 1), PBF_RNDN
    );
    check(rc == 0, "construct below-half spacing");

    if (rc == 0) {
        rc = pbf_sub(a, half, delta, PBF_RNDN);
        check(rc == 0, "construct predecessor of 1/2");

        if (rc == 0) {
            check(pbf_cmp(a, half) < 0,
                  "predecessor is below 1/2");

            rc = pbf_exp_taylor_interval(lo, hi, a);
            check(rc == 0, "predecessor accepted");

            if (rc == 0)
                check_valid_interval(lo, hi,
                                     "predecessor interval ordered");
        }
    }

    /*
     * 5. Immediately above 1/2:
     *    1/2 + 2^-prec.
     */
    rc = pbf_set_ui_2exp(
        delta, 1, -(long)prec, PBF_RNDN
    );
    check(rc == 0, "construct above-half spacing");

    if (rc == 0) {
        rc = pbf_add(a, half, delta, PBF_RNDN);
        check(rc == 0, "construct successor of 1/2");

        if (rc == 0) {
            check(pbf_cmp(a, half) > 0,
                  "successor is above 1/2");
            {



            }
            /*
             * Set sentinel outputs. A rejected input must not
             * modify either endpoint.
             */
            pbf_set_ui(lo, 1, PBF_RNDN);
            pbf_set_ui(hi, 2, PBF_RNDN);

            rc = pbf_exp_taylor_interval(lo, hi, a);

            check(rc == -1, "successor rejected");
            check(pbf_cmp_ui(lo, 1) == 0,
                  "rejection preserves lower output");
            check(pbf_cmp_ui(hi, 2) == 0,
                  "rejection preserves upper output");
        }
    }

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(delta);
    pbf_clear(half);
    pbf_clear(a);
}

int main(void)
{
    static const pbf_prec_t precisions[] = {
        2, 53, 127, 257, 1024
    };

    size_t i;

    for (i = 0;
         i < sizeof(precisions) / sizeof(precisions[0]);
         ++i) {
        run_case(precisions[i]);
    }

    printf("checks=%d failures=%d limbs=%d\n",
           checks, failures, PBN_B);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static int failures, checks;

static const pbf_rnd_t prnd[] = {
    PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA
};

static const mpfr_rnd_t mrnd[] = {
    MPFR_RNDN, MPFR_RNDZ, MPFR_RNDU, MPFR_RNDD, MPFR_RNDA
};

static int compare(pbf_srcptr p, mpfr_srcptr m)
{
    /* hassan: Compare special values before finite string conversion. */
    if (mpfr_nan_p(m))
        return pbf_nan_p(p);

    if (mpfr_inf_p(m)) {
        if (!pbf_inf_p(p))
            return 0;

        return (mpfr_sgn(m) < 0) == (pbf_sgn(p) < 0);
    }

    if (mpfr_zero_p(m)) {
        if (!pbf_zero_p(p))
            return 0;

        /* hassan: pbf_sgn() may return zero for both signed zeros.
         * Inspect the sign through the signed-zero-preserving conversion.
         */
        return (int)mpfr_signbit(m) ==
               (int)signbit(pbf_get_d(p, PBF_RNDN));
    }

    if (pbf_nan_p(p) || pbf_inf_p(p) || pbf_zero_p(p))
        return 0;

    long pe;
    mpfr_exp_t me;
    char *ps = pbf_get_str(NULL, &pe, 2, 0, p, PBF_RNDN);
    char *ms = mpfr_get_str(NULL, &me, 2, 0, m, MPFR_RNDN);

    int ok = ps && ms && pe == (long)me && strcmp(ps, ms) == 0;

    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);

    return ok;
}

static void check(const char *op, unsigned long u,
                  const char *input, int alias)
{
    pbf_t x, r;
    mpfr_t mx, mr;
    pbf_init2(x, 128);
    pbf_init2(r, 53);
    mpfr_init2(mx, 128);
    mpfr_init2(mr, 53);

    if (pbf_set_str(x, input, 10, PBF_RNDN) ||
        mpfr_set_str(mx, input, 10, MPFR_RNDN)) {
        printf("Input parse failure: %s\n", input);
        failures++;
        goto done;
    }

    for (unsigned i = 0; i < sizeof(prnd)/sizeof(prnd[0]); ++i) {
        int pt, mt;

        if (alias) {
            pbf_set(r, x, PBF_RNDN);
            mpfr_set(mr, mx, MPFR_RNDN);
        }

        if (strcmp(op, "mul") == 0) {
            pt = pbf_mul_ui(alias ? r : r, alias ? r : x, u, prnd[i]);
            mt = mpfr_mul_ui(mr, alias ? mr : mx, u, mrnd[i]);
        } else if (strcmp(op, "div") == 0) {
            pt = pbf_div_ui(r, alias ? r : x, u, prnd[i]);
            mt = mpfr_div_ui(mr, alias ? mr : mx, u, mrnd[i]);
        } else {
            pt = pbf_ui_div(r, u, alias ? r : x, prnd[i]);
            mt = mpfr_ui_div(mr, u, alias ? mr : mx, mrnd[i]);
        }

        if (!compare(r, mr) || ((pt > 0) != (mt > 0)) ||
            ((pt < 0) != (mt < 0))) {
            printf("%s mismatch: u=%lu x=%s alias=%d mode=%u "
                   "PBF ternary=%d MPFR ternary=%d\n",
                   op, u, input, alias, i, pt, mt);
            failures++;
        }
        checks++;
    }

done:
    pbf_clear(x);
    pbf_clear(r);
    mpfr_clear(mx);
    mpfr_clear(mr);
}

int main(void)
{
    static const unsigned long nums[] = {
        0UL, 1UL, 2UL, 3UL, ULONG_MAX / 2,
        ULONG_MAX - 1, ULONG_MAX
    };
    static const char *values[] = {
        "0", "-0", "1", "-1", "1.5", "-1.5",
        "0.1", "-0.1", "123456789.125", "-987654321.75"
    };

    for (unsigned i = 0; i < sizeof(nums)/sizeof(nums[0]); ++i) {
        for (unsigned j = 0; j < sizeof(values)/sizeof(values[0]); ++j) {
            check("mul", nums[i], values[j], 0);
            check("div", nums[i], values[j], 0);
            check("ui_div", nums[i], values[j], 0);
        }
    }

    /* Alias coverage with representative values and nonzero divisors. */
    for (unsigned i = 1; i < sizeof(nums)/sizeof(nums[0]); ++i) {
        check("mul", nums[i], "1.5", 1);
        check("div", nums[i], "-3.25", 1);
        check("ui_div", nums[i], "3.25", 1);
    }

    printf("\nChecks: %d\nFailures: %d\n", checks, failures);
    return failures ? 1 : 0;
}

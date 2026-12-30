#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <stdio.h>
#include <string.h>

static int compare(pbf_srcptr p, mpfr_srcptr m)
{
    pbf_exp_t pe = 0;
    mpfr_exp_t me = 0;
    char *ps = pbf_get_str(NULL, &pe, 2, 0, p, PBF_RNDN);
    char *ms = mpfr_get_str(NULL, &me, 2, 0, m, MPFR_RNDN);
    int equal = ps && ms && pe == me && strcmp(ps, ms) == 0;

    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);
    return equal;
}

int main(void)
{
    static const char *values[] = {
        "0", "-0", "1", "-1", "1.5", "-1.5",
        "0.5", "-0.5", "0.1", "-0.1",
        "1.999999999999999999", "-1.999999999999999999",
        "123456789.75", "-123456789.75",
        "1e-100", "-1e-100", "1e100", "-1e100"
    };

    pbf_t x, r, alias;
    mpfr_t mx, mr;
    int failures = 0, checks = 0;

    pbf_init2(x, 256);
    pbf_init2(r, 256);
    pbf_init2(alias, 256);
    mpfr_init2(mx, 256);
    mpfr_init2(mr, 256);

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if (pbf_set_str(x, values[i], 10, PBF_RNDN) ||
            mpfr_set_str(mx, values[i], 10, MPFR_RNDN)) {
            printf("PARSE FAILURE: %s\n", values[i]);
            failures++;
            continue;
        }

        int pt = pbf_floor(r, x);
        int mt = mpfr_floor(mr, mx);
        int equal = compare(r, mr);
        int ok = equal && pt == mt;

        printf("%-30s PBF ternary=%d MPFR ternary=%d value=%s\n",
               values[i], pt, mt, ok ? "PASS" : "FAIL");

        if (!ok) failures++;
        checks++;

        /* In-place alias: floor(alias, alias). */
        pbf_set(alias, x, PBF_RNDN);
        int at = pbf_floor(alias, alias);
        int alias_ok = compare(alias, mr) &&
                       ((at > 0) == (mt > 0)) &&
                       ((at < 0) == (mt < 0));

        printf("%-30s alias ternary=%d value=%s\n",
               values[i], at, alias_ok ? "PASS" : "FAIL");

        if (!alias_ok) failures++;
        checks++;
    }

    pbf_clear(x);
    pbf_clear(r);
    pbf_clear(alias);
    mpfr_clear(mx);
    mpfr_clear(mr);

    printf("\nChecks: %d\nFailures: %d\n", checks, failures);
    return failures ? 1 : 0;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <limits.h>
#include <stdio.h>

int main(void)
{
    static const pbf_rnd_t prnd[] = {
        PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA, PBF_RNDNA
    };
    static const mpfr_rnd_t mrnd[] = {
        MPFR_RNDN, MPFR_RNDZ, MPFR_RNDU, MPFR_RNDD, MPFR_RNDA, MPFR_RNDNA
    };
    static const char *names[] = {
        "RNDN", "RNDZ", "RNDU", "RNDD", "RNDA", "RNDNA"
    };
    static const char *values[] = {
        "0", "-0", "1.5", "-1.5",
        "9223372036854775806",
        "9223372036854775807",
        "9223372036854775808",
        "9223372036854775807.25",
        "9223372036854775807.5",
        "9223372036854775807.75",
        "-9223372036854775807",
        "-9223372036854775808",
        "-9223372036854775809",
        "-9223372036854775808.25",
        "-9223372036854775808.5",
        "-9223372036854775808.75",
        "1e100", "-1e100"
    };

    pbf_t x;
    mpfr_t mx;
    int failures = 0, checks = 0;

    pbf_init2(x, 256);
    mpfr_init2(mx, 256);

    for (size_t j = 0; j < sizeof(values) / sizeof(values[0]); ++j) {
        if (pbf_set_str(x, values[j], 10, PBF_RNDN) != 0 ||
            mpfr_set_str(mx, values[j], 10, MPFR_RNDN) != 0) {
            printf("PARSE FAILURE: %s\n", values[j]);
            failures++;
            continue;
        }

        for (int i = 0; i < 6; ++i) {
            long pv = pbf_get_si(x, prnd[i]);
            long mv = mpfr_get_si(mx, mrnd[i]);
            int ok = pv == mv;

            printf("%-26s %-5s PBF=%ld MPFR=%ld %s\n",
                   values[j], names[i], pv, mv, ok ? "PASS" : "FAIL");

            if (!ok) failures++;
            checks++;
        }
    }

    pbf_set_inf(x, 1);
    mpfr_set_inf(mx, 1);
    for (int i = 0; i < 6; ++i) {
        long pv = pbf_get_si(x, prnd[i]);
        long mv = mpfr_get_si(mx, mrnd[i]);
        if (pv != mv) failures++;
        checks++;
    }

    pbf_set_inf(x, -1);
    mpfr_set_inf(mx, -1);
    for (int i = 0; i < 6; ++i) {
        long pv = pbf_get_si(x, prnd[i]);
        long mv = mpfr_get_si(mx, mrnd[i]);
        if (pv != mv) failures++;
        checks++;
    }

    pbf_set_nan(x);
    mpfr_set_nan(mx);
    for (int i = 0; i < 6; ++i) {
        long pv = pbf_get_si(x, prnd[i]);
        long mv = mpfr_get_si(mx, mrnd[i]);
        if (pv != mv) failures++;
        checks++;
    }

    pbf_clear(x);
    mpfr_clear(mx);

    printf("\nChecks: %d\nFailures: %d\n", checks, failures);
    return failures ? 1 : 0;
}

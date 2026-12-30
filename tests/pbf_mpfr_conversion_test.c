#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const char *inputs[] = {
        "0",
        "1",
        "-1",
        "1.5",
        "-1.5",
        "0.1",
        "1.0000000000000000000000000000000000001",
        "3.14159265358979323846264338327950288419716939937510",
        "1e-100",
        "1e100"
    };

    const size_t count = sizeof(inputs) / sizeof(inputs[0]);
    size_t i;
    int failures = 0;

    pbf_t x;
    mpfr_t y;

    pbf_init2(x, 256);
    mpfr_init2(y, 256);

    for (i = 0; i < count; ++i) {
        pbf_exp_t pe = 0;
        mpfr_exp_t me = 0;
        char *ps;
        char *ms;

        int pr = pbf_set_str(x, inputs[i], 10, PBF_RNDN);
        int mr = mpfr_set_str(y, inputs[i], 10, MPFR_RNDN);

        if (pr != 0 || mr != 0) {
            printf("PARSE FAILURE: %s (PBF=%d, MPFR=%d)\n",
                   inputs[i], pr, mr);
            failures++;
            continue;
        }

        ps = pbf_get_str(NULL, &pe, 2, 256, x, PBF_RNDN);
        ms = mpfr_get_str(NULL, &me, 2, 256, y, MPFR_RNDN);

        if (!ps || !ms) {
            printf("EXPORT FAILURE: %s\n", inputs[i]);
            failures++;
        } else if (pe != me || strcmp(ps, ms) != 0) {
            printf("MISMATCH: %s\n", inputs[i]);
            printf("  PBF : %s @ %ld\n", ps, (long)pe);
            printf("  MPFR: %s @ %ld\n", ms, (long)me);
            failures++;
        } else {
            printf("PASS: %s\n", inputs[i]);
        }

        if (ps) pbf_free_str(ps);
        if (ms) mpfr_free_str(ms);
    }

    pbf_clear(x);
    mpfr_clear(y);

    printf("\nConversion failures: %d / %zu\n", failures, count);
    return failures ? 1 : 0;
}

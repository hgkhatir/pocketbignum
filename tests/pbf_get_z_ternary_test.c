#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <stdio.h>
#include <string.h>

static void set_special(pbf_ptr x, mpfr_ptr mx, int kind)
{
    switch (kind) {
        case 0:
            pbf_set_zero(x, 1);
            mpfr_set_zero(mx, 1);
            break;
        case 1:
            pbf_set_zero(x, -1);
            mpfr_set_zero(mx, -1);
            break;
        case 2:
            pbf_set_inf(x, 1);
            mpfr_set_inf(mx, 1);
            break;
        case 3:
            pbf_set_inf(x, -1);
            mpfr_set_inf(mx, -1);
            break;
        default:
            pbf_set_nan(x);
            mpfr_set_nan(mx);
            break;
    }
}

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
    static const char *inputs[] = {
        "1.5", "-1.5", "2.25", "-2.25",
        "0.5", "-0.5", "0.1", "-0.1",
        "3.0", "-3.0",
        "2.5", "-2.5", "3.5", "-3.5"
    };

    pbf_t x;
    mpfr_t mx;
    pbz_t pz;
    mpz_t mz;
    int failures = 0;
    int checks = 0;

    pbf_init2(x, 128);
    mpfr_init2(mx, 128);
    pbz_init(pz);
    mpz_init(mz);

    for (size_t j = 0; j < sizeof(inputs) / sizeof(inputs[0]); ++j) {
        if (pbf_set_str(x, inputs[j], 10, PBF_RNDN) != 0 ||
            mpfr_set_str(mx, inputs[j], 10, MPFR_RNDN) != 0) {
            printf("PARSE FAILURE: %s\n", inputs[j]);
            failures++;
            continue;
        }

        for (int i = 0; i < 6; ++i) {
            int pt = pbf_get_z(pz, x, prnd[i]);
            int mt = mpfr_get_z(mz, mx, mrnd[i]);

            char pbuf[256];
            char mbuf[256];

            if (!pbz_get_str(pbuf, 10, pz) ||
                !mpz_get_str(mbuf, 10, mz)) {
                printf("STRING CONVERSION FAILURE: %s %s\n",
                       inputs[j], names[i]);
                failures++;
                checks++;
                continue;
            }

            int values_equal = strcmp(pbuf, mbuf) == 0;
            int ternary_equal = pt == mt;

            printf("%-8s %-5s PBF=%s (%d), MPFR=%s (%d): %s\n",
                   inputs[j], names[i], pbuf, pt, mbuf, mt,
                   values_equal && ternary_equal ? "PASS" : "FAIL");

            if (!values_equal || !ternary_equal)
                failures++;

            checks++;
        }
    }

    static const char *special_names[] = {
        "+0", "-0", "+Inf", "-Inf", "NaN"
    };

    for (int j = 0; j < 5; ++j) {
        set_special(x, mx, j);

        for (int i = 0; i < 6; ++i) {
            /* Use nonzero sentinels to verify destination overwrite. */
            pbz_set_ui(pz, 123);
            mpz_set_ui(mz, 123);

            int pt = pbf_get_z(pz, x, prnd[i]);
            int mt = mpfr_get_z(mz, mx, mrnd[i]);

            char pbuf[256];
            char mbuf[256];

            int values_equal =
                pbz_get_str(pbuf, 10, pz) != NULL &&
                mpz_get_str(mbuf, 10, mz) != NULL &&
                strcmp(pbuf, mbuf) == 0;
            int ternary_equal = pt == mt;

            printf("%-8s %-5s PBF=%d, MPFR=%d: %s\n",
                   special_names[j], names[i], pt, mt,
                   values_equal && ternary_equal ? "PASS" : "FAIL");

            if (!values_equal || !ternary_equal)
                failures++;

            checks++;
        }
    }

    mpz_clear(mz);
    pbz_clear(pz);
    mpfr_clear(mx);
    pbf_clear(x);

    printf("\nChecks: %d\nFailures: %d\n", checks, failures);
    return failures ? 1 : 0;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <gmp.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define PREC 2048

typedef struct {
    pbf_rnd_t pbf;
    mpfr_rnd_t mpfr;
    const char *name;
} rounding_case;

static const rounding_case modes[] = {
    { PBF_RNDN,  MPFR_RNDN,  "RNDN"  },
    { PBF_RNDZ,  MPFR_RNDZ,  "RNDZ"  },
    { PBF_RNDU,  MPFR_RNDU,  "RNDU"  },
    { PBF_RNDD,  MPFR_RNDD,  "RNDD"  },
    { PBF_RNDA,  MPFR_RNDA,  "RNDA"  },
    { PBF_RNDNA, MPFR_RNDNA, "RNDNA" }
};

static int checks;
static int failures;


static void check_case(
    pbf_srcptr px,
    mpfr_srcptr mx,
    const char *description
) {
    pbz_t pz;
    mpz_t mz;
    int i;

    pbz_init(pz);
    mpz_init(mz);

    for (i = 0; i < (int)(sizeof(modes) / sizeof(modes[0])); ++i) {
        char ps[400];
        char ms[400];

        int prc = pbf_get_z(pz, px, modes[i].pbf);
        int mrc = mpfr_get_z(mz, mx, modes[i].mpfr);

        char *presult = pbz_get_str(ps, 10, pz);
        char *mresult = mpz_get_str(ms, 10, mz);

        int equal = presult != NULL && mresult != NULL
                    && strcmp(ps, ms) == 0;

        ++checks;

        if (!equal || prc != mrc) {
            ++failures;
            printf("FAIL: %s, %s: value_equal=%d "
                   "pbf_rc=%d mpfr_rc=%d\n",
                   description, modes[i].name, equal, prc, mrc);
            printf("  PBF:  %s\n", presult ? ps : "(conversion failure)");
            printf("  MPFR: %s\n", mresult ? ms : "(conversion failure)");
        }
    }

    mpz_clear(mz);
    pbz_clear(pz);
}


int main(void) {
    static const unsigned long bits[] = {
        127, 255, 511, 1023
    };

    size_t i;
    int sign;

    for (i = 0; i < sizeof(bits) / sizeof(bits[0]); ++i) {
        pbz_t z;
        pbf_t pz, half, x, nx;
        mpz_t mz;
        mpfr_t mpz_value, mh, mx, mnx;
        char description[128];

        pbz_init(z);
        pbz_set_ui(z, 3);
        pbz_setbit(z, bits[i]);

        mpz_init(mz);
        mpz_set_ui(mz, 3);
        mpz_setbit(mz, bits[i]);

        pbf_init2(pz, PREC);
        pbf_init2(half, PREC);
        pbf_init2(x, PREC);
        pbf_init2(nx, PREC);

        mpfr_init2(mpz_value, PREC);
        mpfr_init2(mh, PREC);
        mpfr_init2(mx, PREC);
        mpfr_init2(mnx, PREC);

        pbf_set_z(pz, z, PBF_RNDN);
        pbf_set_si_2exp(half, 1, -1, PBF_RNDN);

        mpfr_set_z(mpz_value, mz, MPFR_RNDN);
        mpfr_set_ui_2exp(mh, 1, -1, MPFR_RNDN);

        for (sign = 0; sign < 2; ++sign) {
            if (sign == 0) {
                pbf_add(x, pz, half, PBF_RNDN);
                mpfr_add(mx, mpz_value, mh, MPFR_RNDN);
            } else {
                pbf_neg(x, pz, PBF_RNDN);
                pbf_sub(x, x, half, PBF_RNDN);
                mpfr_neg(mx, mpz_value, MPFR_RNDN);
                mpfr_sub(mx, mx, mh, MPFR_RNDN);
            }

            snprintf(description, sizeof(description),
                     "2^%lu+3 %s 0.5",
                     bits[i], sign ? "negative -" : "+");
            check_case(x, mx, description);

            pbf_neg(nx, x, PBF_RNDN);
            mpfr_neg(mnx, mx, MPFR_RNDN);

            snprintf(description, sizeof(description),
                     "negated 2^%lu+3 half case", bits[i]);
            check_case(nx, mnx, description);
        }

        mpfr_clear(mnx);
        mpfr_clear(mx);
        mpfr_clear(mh);
        mpfr_clear(mpz_value);

        pbf_clear(nx);
        pbf_clear(x);
        pbf_clear(half);
        pbf_clear(pz);

        mpz_clear(mz);
        pbz_clear(z);
    }

    printf("\nLarge get_z differential test: %d checks, %d failures\n",
           checks, failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

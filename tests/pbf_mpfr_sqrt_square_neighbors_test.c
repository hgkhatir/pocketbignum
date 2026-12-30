#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PREC 384
#define REF_PREC   1024

typedef struct {
    const char *name;
    mpfr_rnd_t mpfr;
    pbf_rnd_t pbf;
} rounding_mode;

static const rounding_mode modes[] = {
    { "RNDN", MPFR_RNDN, PBF_RNDN },
    { "RNDZ", MPFR_RNDZ, PBF_RNDZ },
    { "RNDU", MPFR_RNDU, PBF_RNDU },
    { "RNDD", MPFR_RNDD, PBF_RNDD }
};

static const pbf_prec_t precisions[] = {
    1, 2, 53, 128, 256, 320, 512
};

static unsigned failures;
static unsigned comparisons;
static unsigned printed_failures;

/* Exact MPFR -> PBF conversion through a binary significand. */
static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);

    if (!digits)
        return -1;

    size_t len = strlen(digits);
    size_t ndigits = len;

    if (digits[0] == '-' || digits[0] == '+')
        ndigits--;

    char *input = malloc(len + 40);
    if (!input) {
        mpfr_free_str(digits);
        return -1;
    }

    long shift = (long)e - (long)ndigits;
    snprintf(input, len + 40, "%sp%ld", digits, shift);

    int ret = pbf_set_str(dst, input, 2, PBF_RNDN);

    free(input);
    mpfr_free_str(digits);
    return ret;
}

/* Convert PBF to a higher-precision MPFR value. */
static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;

    char *digits = pbf_get_str(
        NULL, &e, 2,
        (size_t)pbf_get_prec(src),
        src, PBF_RNDN
    );

    if (!digits)
        return -1;

    int ret = mpfr_set_str(dst, digits, 2, MPFR_RNDN);

    if (ret == 0) {
        size_t n = strlen(digits);

        if (digits[0] == '-' || digits[0] == '+')
            n--;

        long shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(digits);
    return ret;
}

static void check_one(
    mpfr_srcptr input,
    unsigned root_index,
    const char *position)
{
    pbf_t px, py;
    mpfr_t reference, converted;

    pbf_init2(px, INPUT_PREC);
    pbf_init2(py, 1);

    mpfr_init2(reference, 512);
    mpfr_init2(converted, REF_PREC);

    if (mpfr_to_pbf(px, input) != 0) {
        printf("Input conversion failed: root=%u position=%s\n",
               root_index, position);
        failures++;
        goto cleanup;
    }

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]);
         pi++) {

        pbf_prec_t precision = precisions[pi];

        pbf_set_prec(py, precision);
        mpfr_set_prec(reference, (mpfr_prec_t)precision);

        for (size_t mi = 0;
             mi < sizeof(modes) / sizeof(modes[0]);
             mi++) {

            const rounding_mode *mode = &modes[mi];

            int mpfr_tern = mpfr_sqrt(
                reference, input, mode->mpfr
            );

            int pbf_tern = pbf_sqrt(
                py, px, mode->pbf
            );

            int conversion = pbf_to_mpfr(converted, py);
            int equal = conversion == 0 &&
                        mpfr_equal_p(reference, converted);

            comparisons++;

            if (!equal || pbf_tern != mpfr_tern) {
                failures++;

                if (printed_failures < 30) {
                    printf(
                        "FAIL root=%u position=%s mode=%s precision=%ld "
                        "ternary(PBF=%d MPFR=%d) equal=%d\n",
                        root_index, position, mode->name,
                        (long)precision,
                        pbf_tern, mpfr_tern, equal
                    );
                    printed_failures++;
                }
            }
        }
    }

cleanup:
    mpfr_clear(converted);
    mpfr_clear(reference);
    pbf_clear(py);
    pbf_clear(px);
}

/*
 * Test a^2 and the adjacent representable input values:
 * nextbelow(a^2), a^2, nextabove(a^2).
 *
 * The square is constructed exactly using GMP integer arithmetic.
 */
static void check_square_neighbors(
    mpz_srcptr root,
    unsigned index)
{
    mpz_t square;
    mpfr_t exact_square, below, above;

    mpz_init(square);
    mpfr_init2(exact_square, INPUT_PREC);
    mpfr_init2(below, INPUT_PREC);
    mpfr_init2(above, INPUT_PREC);

    mpz_mul(square, root, root);
    mpfr_set_z(exact_square, square, MPFR_RNDN);

    if (mpfr_get_z(square, exact_square, MPFR_RNDN) != 0) {
        printf("Internal square construction error: %u\n", index);
        failures++;
        goto cleanup;
    }

    mpfr_set(below, exact_square, MPFR_RNDN);
    mpfr_set(above, exact_square, MPFR_RNDN);

    mpfr_nextbelow(below);
    mpfr_nextabove(above);

    check_one(below, index, "below");
    check_one(exact_square, index, "exact");
    check_one(above, index, "above");

cleanup:
    mpfr_clear(above);
    mpfr_clear(below);
    mpfr_clear(exact_square);
    mpz_clear(square);
}

int main(void)
{
    static const unsigned long small_roots[] = {
        1, 2, 3, 4, 5, 7, 10, 15, 16, 31, 32, 63, 64,
        127, 128, 255, 256, 1023, 1024, 65535, 65536
    };

    mpz_t root;
    gmp_randstate_t random_state;

    mpz_init(root);
    gmp_randinit_mt(random_state);
    gmp_randseed_ui(random_state, 0x71A2B3C4UL);

    printf("===== SMALL EXACT-SQUARE NEIGHBORS =====\n");

    for (unsigned i = 0;
         i < sizeof(small_roots) / sizeof(small_roots[0]);
         i++) {

        mpz_set_ui(root, small_roots[i]);
        check_square_neighbors(root, i);
    }

    printf("===== RANDOM EXACT-SQUARE NEIGHBORS =====\n");

    for (unsigned i = 0; i < 100; i++) {
        unsigned bits = 2 + (i * 191U / 99U);

        mpz_urandomb(root, random_state, bits);
        mpz_setbit(root, bits - 1);

        check_square_neighbors(root, 1000 + i);
    }

    gmp_randclear(random_state);
    mpz_clear(root);
    pbf_free_cache();

    printf("\n===== SUMMARY =====\n");
    printf("Comparisons: %u\n", comparisons);
    printf("Failures:    %u\n", failures);

    return failures ? 1 : 0;
}

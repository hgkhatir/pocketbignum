#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PREC 384
#define RANDOM_CASES 300

typedef struct {
    const char *name;
    mpfr_rnd_t mr;
    pbf_rnd_t pr;
} rounding_mode;

static const rounding_mode modes[] = {
    { "RNDN", MPFR_RNDN, PBF_RNDN },
    { "RNDZ", MPFR_RNDZ, PBF_RNDZ },
    { "RNDU", MPFR_RNDU, PBF_RNDU },
    { "RNDD", MPFR_RNDD, PBF_RNDD }
};

enum { OP_ADD, OP_MUL, OP_DIV };

static unsigned long comparisons;
static unsigned long failures;
static unsigned long printed;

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

    char *input = malloc(len + 48);
    if (!input) {
        mpfr_free_str(digits);
        return -1;
    }

    long shift = (long)e - (long)ndigits;
    snprintf(input, len + 48, "%sp%ld", digits, shift);

    int rc = pbf_set_str(dst, input, 2, PBF_RNDN);

    free(input);
    mpfr_free_str(digits);
    return rc;
}

static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *digits = pbf_get_str(
        NULL, &e, 2, (size_t)pbf_get_prec(src), src, PBF_RNDN);


    if (!digits)
        return -1;

    int rc = mpfr_set_str(dst, digits, 2, MPFR_RNDN);

    if (rc == 0) {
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
    return rc;
}

static int pbf_calc(int op, pbf_ptr r,
                    pbf_srcptr a, pbf_srcptr b, pbf_rnd_t rnd)
{
    switch (op) {
    case OP_ADD: return pbf_add(r, a, b, rnd);
    case OP_MUL: return pbf_mul(r, a, b, rnd);
    default:     return pbf_div(r, a, b, rnd);
    }
}

static int mpfr_calc(int op, mpfr_ptr r,
                     mpfr_srcptr a, mpfr_srcptr b, mpfr_rnd_t rnd)
{
    switch (op) {
    case OP_ADD: return mpfr_add(r, a, b, rnd);
    case OP_MUL: return mpfr_mul(r, a, b, rnd);
    default:     return mpfr_div(r, a, b, rnd);
    }
}

static const char *op_name(int op)
{
    return op == OP_ADD ? "add" : op == OP_MUL ? "mul" : "div";
}

static void check_one(mpfr_srcptr a, mpfr_srcptr b,
                      unsigned index, int op)
{
    static const pbf_prec_t precisions[] = {
        1, 2, 53, 128, 256, 320, 512
    };

    pbf_t pa, pb, pr;
    mpfr_t expected, actual;

    pbf_init2(pa, INPUT_PREC);
    pbf_init2(pb, INPUT_PREC);
    pbf_init2(pr, 1);

    mpfr_init2(expected, 512);
    mpfr_init2(actual, 1024);

    if (mpfr_to_pbf(pa, a) != 0 || mpfr_to_pbf(pb, b) != 0) {
        printf("Input conversion failed at case %u\n", index);
        failures++;
        goto cleanup;
    }

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]); ++pi) {

        pbf_prec_t prec = precisions[pi];
        pbf_set_prec(pr, prec);
        mpfr_set_prec(expected, (mpfr_prec_t)prec);

        for (size_t mi = 0;
             mi < sizeof(modes) / sizeof(modes[0]); ++mi) {

            const rounding_mode *m = &modes[mi];

            int mt = mpfr_calc(op, expected, a, b, m->mr);
            int pt = pbf_calc(op, pr, pa, pb, m->pr);

            int conv = pbf_to_mpfr(actual, pr);
            int equal = conv == 0 && mpfr_equal_p(expected, actual);

            comparisons++;

            if (!equal || pt != mt) {
                failures++;

                if (printed++ < 30) {
                    printf("FAIL op=%s case=%u precision=%ld mode=%s "
                           "ternary(PBF=%d MPFR=%d) equal=%d\n",
                           op_name(op), index, (long)prec,
                           m->name, pt, mt, equal);
                }
            }
        }
    }

cleanup:
    mpfr_clear(actual);
    mpfr_clear(expected);
    pbf_clear(pr);
    pbf_clear(pb);
    pbf_clear(pa);
}

int main(void)
{
    mpfr_t a, b;
    mpz_t z;
    gmp_randstate_t state;

    mpfr_init2(a, INPUT_PREC);
    mpfr_init2(b, INPUT_PREC);
    mpz_init(z);
    gmp_randinit_default(state);
    gmp_randseed_ui(state, 0x50424e31UL);

    printf("===== PocketBignum / MPFR differential test =====\n");
    printf("Random cases: %d\n", RANDOM_CASES);

    for (unsigned i = 0; i < RANDOM_CASES; ++i) {
        mpz_urandomb(z, state, INPUT_PREC);
        mpz_setbit(z, INPUT_PREC - 1);
        mpfr_set_z(a, z, MPFR_RNDN);

        mpz_urandomb(z, state, INPUT_PREC);
        mpz_setbit(z, INPUT_PREC - 1);
        mpfr_set_z(b, z, MPFR_RNDN);

        long ea = (long)((i * 37U + 113U) % 2001U) - 1000;
        long eb = (long)((i * 71U + 307U) % 2001U) - 1000;

        mpfr_mul_2si(a, a, ea, MPFR_RNDN);
        mpfr_mul_2si(b, b, eb, MPFR_RNDN);

        /* Alternate signs to exercise signed arithmetic. */
        if (i & 1U) mpfr_neg(a, a, MPFR_RNDN);
        if (i & 2U) mpfr_neg(b, b, MPFR_RNDN);

        check_one(a, b, i, OP_ADD);
        check_one(a, b, i, OP_MUL);
        check_one(a, b, i, OP_DIV);
    }

    gmp_randclear(state);
    mpz_clear(z);
    mpfr_clear(b);
    mpfr_clear(a);

    printf("\nComparisons: %lu\nFailures: %lu\n",
           comparisons, failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

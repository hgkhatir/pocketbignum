#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PREC 384
#define RANDOM_CASES 500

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

typedef enum {
    OP_ADD,
    OP_MUL,
    OP_DIV
} operation;

static unsigned failures;
static unsigned comparisons;
static unsigned printed_failures;

/* Exact MPFR -> PBF conversion. */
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

/* Convert PBF to MPFR for comparison. */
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

static int calculate_pbf(
    operation op, pbf_ptr r,
    pbf_srcptr a, pbf_srcptr b, pbf_rnd_t rnd)
{
    switch (op) {
        case OP_ADD: return pbf_add(r, a, b, rnd);
        case OP_MUL: return pbf_mul(r, a, b, rnd);
        case OP_DIV: return pbf_div(r, a, b, rnd);
    }

    return 0;
}

static int calculate_mpfr(
    operation op, mpfr_ptr r,
    mpfr_srcptr a, mpfr_srcptr b, mpfr_rnd_t rnd)
{
    switch (op) {
        case OP_ADD: return mpfr_add(r, a, b, rnd);
        case OP_MUL: return mpfr_mul(r, a, b, rnd);
        case OP_DIV: return mpfr_div(r, a, b, rnd);
    }

    return 0;
}

static const char *operation_name(operation op)
{
    switch (op) {
        case OP_ADD: return "addition";
        case OP_MUL: return "multiplication";
        case OP_DIV: return "division";
    }

    return "unknown";
}

static void check_case(
    operation op,
    mpfr_srcptr a,
    mpfr_srcptr b,
    unsigned index,
    const char *category)
{
    static const pbf_prec_t precisions[] = {
        1, 2, 53, 128, 256, 320, 512
    };

    pbf_t pa, pb, pr;
    mpfr_t reference, converted;

    pbf_init2(pa, INPUT_PREC);
    pbf_init2(pb, INPUT_PREC);
    pbf_init2(pr, 1);

    mpfr_init2(reference, 512);
    mpfr_init2(converted, 1024);

    if (mpfr_to_pbf(pa, a) != 0 ||
        mpfr_to_pbf(pb, b) != 0) {
        printf("Input conversion failed: %s case=%u\n",
               category, index);
        failures++;
        goto cleanup;
    }

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]);
         pi++) {

        pbf_prec_t precision = precisions[pi];

        pbf_set_prec(pr, precision);
        mpfr_set_prec(reference, (mpfr_prec_t)precision);

        for (size_t mi = 0;
             mi < sizeof(modes) / sizeof(modes[0]);
             mi++) {

            const rounding_mode *mode = &modes[mi];

            int mpfr_tern = calculate_mpfr(
                op, reference, a, b, mode->mpfr
            );

            int pbf_tern = calculate_pbf(
                op, pr, pa, pb, mode->pbf
            );

            int conversion = pbf_to_mpfr(converted, pr);

            int equal = conversion == 0 &&
                        mpfr_equal_p(reference, converted);

            comparisons++;

            if (!equal || pbf_tern != mpfr_tern) {
                failures++;

                if (printed_failures < 30) {
                    printf(
                        "FAIL %-16s category=%s case=%u "
                        "precision=%ld mode=%s "
                        "ternary(PBF=%d MPFR=%d) equal=%d\n",
                        operation_name(op), category, index,
                        (long)precision, mode->name,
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

    pbf_clear(pr);
    pbf_clear(pb);
    pbf_clear(pa);
}

static void set_random_value(
    mpfr_ptr x,
    mpz_t z,
    gmp_randstate_t state,
    unsigned index,
    unsigned salt)
{
    mpz_urandomb(z, state, INPUT_PREC);
    mpz_setbit(z, INPUT_PREC - 1);

    mpfr_set_z(x, z, MPFR_RNDN);

    long exponent = (long)((index * 37 + salt * 113) % 2001) - 1000;
    mpfr_mul_2si(x, x, exponent, MPFR_RNDN);

    if ((index + salt) & 1)
        mpfr_neg(x, x, MPFR_RNDN);
}

int main(void)
{
    static const char *values[][2] = {
        { "1", "2" },
        { "1", "-1" },
        { "-1", "1" },
        { "-1", "-1" },
        { "3", "7" },
        { "-3", "7" },
        { "3", "-7" },
        { "-3", "-7" },
        { "0.5", "0.25" },
        { "-0.5", "0.25" },
        { "0.125", "-0.125" },
        { "1.5", "0.5" },
        { "100", "-99" },
        { "1e-100", "1e100" },
        { "-1e-100", "1e100" }
    };

    mpfr_t a, b;
    mpz_t z;
    gmp_randstate_t state;

    mpfr_init2(a, INPUT_PREC);
    mpfr_init2(b, INPUT_PREC);
    mpz_init(z);

    gmp_randinit_mt(state);
    gmp_randseed_ui(state, 0xD1EC7EDUL);

    printf("===== REPRESENTATIVE INPUTS =====\n");

    for (unsigned i = 0;
         i < sizeof(values) / sizeof(values[0]);
         i++) {

        if (mpfr_set_str(a, values[i][0], 10, MPFR_RNDN) != 0 ||
            mpfr_set_str(b, values[i][1], 10, MPFR_RNDN) != 0) {
            printf("Input parsing failed at case %u\n", i);
            failures++;
            continue;
        }

        for (operation op = OP_ADD; op <= OP_DIV; op++) {
            check_case(op, a, b, i, "representative");
        }
    }

    printf("===== RANDOM INPUTS =====\n");

    for (unsigned i = 0; i < RANDOM_CASES; i++) {
        set_random_value(a, z, state, i, 1);
        set_random_value(b, z, state, i, 2);

        /* Avoid a zero divisor. */
        if (mpfr_zero_p(b))
            mpfr_set_ui(b, 1, MPFR_RNDN);

        for (operation op = OP_ADD; op <= OP_DIV; op++) {
            check_case(op, a, b, i, "random");
        }
    }

    gmp_randclear(state);
    mpz_clear(z);
    mpfr_clear(b);
    mpfr_clear(a);

    pbf_free_cache();

    printf("\n===== SUMMARY =====\n");
    printf("Comparisons: %u\n", comparisons);
    printf("Failures:    %u\n", failures);

    return failures ? 1 : 0;
}

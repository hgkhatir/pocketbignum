#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_PREC 384
#define REF_PREC   1024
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

/* Convert PBF to a higher-precision MPFR value for exact comparison. */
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

static unsigned failures;
static unsigned comparisons;
static unsigned printed_failures;

static void report_failure(
    const char *category,
    unsigned index,
    const char *mode,
    int p,
    int pbf_tern,
    int mpfr_tern,
    int equal)
{
    failures++;

    if (printed_failures < 20) {
        printf(
            "FAIL %-12s case=%u mode=%s precision=%d "
            "ternary(PBF=%d MPFR=%d) equal=%d\n",
            category, index, mode, p,
            pbf_tern, mpfr_tern, equal
        );
        printed_failures++;
    }
}

/*
 * Compare one input against MPFR.
 * If test_alias is nonzero, also test r == x.
 */
static void check_sqrt(
    mpfr_srcptr input,
    unsigned index,
    const char *category,
    int test_alias)
{
    static const pbf_prec_t precisions[] = {
        1, 2, 53, 128, 256, 320, 512
    };

    pbf_t px, py, alias;
    mpfr_t reference, converted, alias_input;

    pbf_init2(px, INPUT_PREC);
    pbf_init2(py, 1);
    pbf_init2(alias, INPUT_PREC);

    mpfr_init2(reference, 512);
    mpfr_init2(converted, REF_PREC);
    mpfr_init2(alias_input, REF_PREC);

    if (mpfr_to_pbf(px, input) != 0) {
        printf("Input conversion failed in %s case %u\n",
               category, index);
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
                report_failure(
                    category, index, mode->name,
                    (int)precision,
                    pbf_tern, mpfr_tern, equal
                );
            }

            if (test_alias) {
                pbf_set_prec(alias, precision);

                if (mpfr_to_pbf(alias, input) != 0) {
                    failures++;
                    continue;
                }

                /*
                 * The alias input may have been rounded when converted
                 * to the target PBF precision. Build the MPFR reference
                 * from that actual PBF input, not from the original.
                 */
                if (pbf_to_mpfr(alias_input, alias) != 0) {
                    failures++;
                    continue;
                }

                int alias_mpfr_tern = mpfr_sqrt(
                    reference, alias_input, mode->mpfr
                );

                int alias_tern = pbf_sqrt(
                    alias, alias, mode->pbf
                );

                conversion = pbf_to_mpfr(converted, alias);
                equal = conversion == 0 &&
                        mpfr_equal_p(reference, converted);

                comparisons++;

                if (!equal || alias_tern != alias_mpfr_tern) {
                    report_failure(
                        "alias", index, mode->name,
                        (int)precision,
                        alias_tern, alias_mpfr_tern, equal
                    );
                }
            }
        }
    }

cleanup:
    mpfr_clear(alias_input);
    mpfr_clear(converted);
    mpfr_clear(reference);

    pbf_clear(alias);
    pbf_clear(py);
    pbf_clear(px);
}

static void set_random_positive(
    mpfr_ptr x,
    mpz_t z,
    gmp_randstate_t state,
    unsigned index)
{
    mpz_urandomb(z, state, INPUT_PREC);

    /* Ensure the generated integer is nonzero. */
    mpz_setbit(z, INPUT_PREC - 1);

    mpfr_set_z(x, z, MPFR_RNDN);

    /* Deterministic exponent coverage from -1000 through +1000. */
    long exponent = (long)(index % 2001) - 1000;

    mpfr_mul_2si(x, x, exponent, MPFR_RNDN);
}

int main(void)
{
    static const char *exact_values[] = {
        "0",
        "1",
        "2",
        "4",
        "9",
        "16",
        "0.25",
        "0.5",
        "1.5",
        "2.25",
        "100",
        "1e-100",
        "1e100"
    };

    mpfr_t input;
    mpz_t random_integer;
    gmp_randstate_t random_state;

    mpfr_init2(input, INPUT_PREC);
    mpz_init(random_integer);

    gmp_randinit_mt(random_state);
    gmp_randseed_ui(random_state, 0x5A17C0DEUL);

    printf("===== EXACT / REPRESENTATIVE INPUTS =====\n");

    for (unsigned i = 0;
         i < sizeof(exact_values) / sizeof(exact_values[0]);
         i++) {

        if (mpfr_set_str(input, exact_values[i], 10, MPFR_RNDN) != 0) {
            printf("Could not parse test input: %s\n", exact_values[i]);
            failures++;
            continue;
        }

        check_sqrt(input, i, "representative", 1);
    }

    printf("===== EXACT INTEGER SQUARES =====\n");

    for (unsigned i = 0; i < 100; i++) {
        mpz_urandomb(random_integer, random_state, 192);
        mpz_setbit(random_integer, 191);

        mpz_mul(random_integer, random_integer, random_integer);
        mpfr_set_z(input, random_integer, MPFR_RNDN);

        check_sqrt(input, i, "integer-square", 0);
    }

    printf("===== RANDOM INPUTS =====\n");

    for (unsigned i = 0; i < RANDOM_CASES; i++) {
        set_random_positive(
            input, random_integer, random_state, i
        );

        check_sqrt(input, i, "random", 0);
    }

    gmp_randclear(random_state);
    mpz_clear(random_integer);
    mpfr_clear(input);

    pbf_free_cache();

    printf("\n===== SUMMARY =====\n");
    printf("Comparisons: %u\n", comparisons);
    printf("Failures:    %u\n", failures);

    return failures ? 1 : 0;
}

#include <gmp.h>
#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define INPUT_PREC 320
#define REF_PREC   2048
#define RANDOM_CASES 1000

typedef struct {
    pbf_rnd_t pbf;
    mpfr_rnd_t mpfr;
    const char *name;
} rounding_mode_t;

static const rounding_mode_t modes[] = {
    { PBF_RNDN, MPFR_RNDN, "RNDN" },
    { PBF_RNDZ, MPFR_RNDZ, "RNDZ" },
    { PBF_RNDU, MPFR_RNDU, "RNDU" },
    { PBF_RNDD, MPFR_RNDD, "RNDD" },
    { PBF_RNDA, MPFR_RNDA, "RNDA" }
};

static const pbf_prec_t precisions[] = {
    1, 2, 53, 128, 256, 512
};

static unsigned long attempts = 0;
static unsigned long comparisons = 0;
static unsigned long uncertified = 0;
static unsigned long failures = 0;

/* Convert an MPFR value to PBF without losing input bits. */
static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src)
{
    if (!mpfr_number_p(src))
        return -1;

    mpfr_exp_t e;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);
    if (!digits)
        return -1;

    size_t n = strlen(digits);
    int negative = digits[0] == '-';
    size_t ndigits = n - (negative ? 1 : 0);

    long shift = (long)e - (long)ndigits;
    size_t needed = n + 48;
    char *input = malloc(needed);

    if (!input) {
        mpfr_free_str(digits);
        return -1;
    }

    snprintf(input, needed, "%sp%ld", digits, shift);

    int rc = pbf_set_str(dst, input, 2, PBF_RNDN);

    free(input);
    mpfr_free_str(digits);
    return rc;
}

/* Convert a finite PBF value to MPFR at sufficient precision. */
static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    long e;
    char *digits = pbf_get_str(
        NULL, &e, 2, pbf_get_prec(src), src, PBF_RNDN
    );

    if (!digits)
        return -1;

    size_t n = strlen(digits);
    size_t ndigits = n - (digits[0] == '-' ? 1 : 0);

    if (mpfr_set_str(dst, digits, 2, MPFR_RNDN) != 0) {
        pbf_free_str(digits);
        return -1;
    }

    long shift = e - (long)ndigits;

    if (shift >= 0)
        mpfr_mul_2si(dst, dst, shift, MPFR_RNDN);
    else
        mpfr_div_2si(dst, dst, -shift, MPFR_RNDN);

    pbf_free_str(digits);
    return 0;
}

static void check_case(
    mpfr_srcptr input,
    pbf_prec_t output_prec,
    const rounding_mode_t *mode,
    const char *category)
{
    attempts++;

    pbf_t x, result;
    mpfr_t reference, converted, exact_input;

    pbf_init2(x, INPUT_PREC);
    pbf_init2(result, output_prec);

    mpfr_init2(exact_input, REF_PREC);
    mpfr_init2(reference, output_prec);
    mpfr_init2(converted, REF_PREC);

    if (mpfr_to_pbf(x, input) != 0) {
        fprintf(stderr, "Input conversion failed\n");
        failures++;
        goto cleanup;
    }

    /* Use the actual PBF input as the MPFR reference operand. */
    if (pbf_to_mpfr(exact_input, x) != 0) {
        fprintf(stderr, "PBF input conversion failed\n");
        failures++;
        goto cleanup;
    }

    /* Confirm that the input conversion preserved every input bit. */
    if (!mpfr_equal_p(exact_input, input)) {
        fprintf(stderr, "Input conversion changed the value\\n");
        failures++;
        goto cleanup;
    }

    int pbf_tern = pbf_log(result, x, mode->pbf);
    int mpfr_tern = mpfr_log(reference, exact_input, mode->mpfr);

    /*
     * -2 is a certification-limit status, not a rounding direction.
     * Keep it separate from actual numerical mismatches.
     */
    if (pbf_tern == -2) {
        uncertified++;
        goto cleanup;
    }

    if (pbf_to_mpfr(converted, result) != 0) {
        fprintf(stderr, "PBF result conversion failed\n");
        failures++;
        goto cleanup;
    }

    comparisons++;

    int value_ok = mpfr_equal_p(reference, converted);
    int ternary_ok = pbf_tern == mpfr_tern;

    if (!value_ok || !ternary_ok) {
        failures++;

        fprintf(stderr,
            "FAIL %-12s prec=%-3ld mode=%-4s "
            "value=%s ternary=%s (PBF=%d MPFR=%d)\n",
            category,
            (long)output_prec,
            mode->name,
            value_ok ? "OK" : "MISMATCH",
            ternary_ok ? "OK" : "MISMATCH",
            pbf_tern,
            mpfr_tern
        );

        if (!value_ok) {
            mpfr_printf("  input:     %.20Re\n", exact_input);
            mpfr_printf("  MPFR log:  %.30Re\n", reference);
            mpfr_printf("  PBF log:   %.30Re\n", converted);
        }
    }

cleanup:
    mpfr_clear(exact_input);
    mpfr_clear(reference);
    mpfr_clear(converted);
    pbf_clear(x);
    pbf_clear(result);
}

static void run_input(
    mpfr_srcptr input,
    const char *category)
{
    for (size_t p = 0; p < sizeof(precisions) / sizeof(precisions[0]); ++p) {
        for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); ++m) {
            check_case(input, precisions[p], &modes[m], category);
        }
    }
}

static void test_near_one(void)
{
    mpfr_t x, delta;
    mpfr_init2(x, INPUT_PREC);
    mpfr_init2(delta, INPUT_PREC);

    for (long k = 1; k < INPUT_PREC; ++k) {
        mpfr_set_ui(x, 1, MPFR_RNDN);
        mpfr_set_ui_2exp(delta, 1, -k, MPFR_RNDN);

        mpfr_add(x, x, delta, MPFR_RNDN);
        run_input(x, "near-one-above");

        mpfr_set_ui(x, 1, MPFR_RNDN);
        mpfr_sub(x, x, delta, MPFR_RNDN);
        run_input(x, "near-one-below");
    }

    mpfr_clear(x);
    mpfr_clear(delta);
}

static void test_powers_of_two(void)
{
    mpfr_t x;
    mpfr_init2(x, INPUT_PREC);

    for (long e = -1000; e <= 1000; e += 25) {
        mpfr_set_ui_2exp(x, 1, e, MPFR_RNDN);
        run_input(x, "power-of-two");

        mpfr_nextbelow(x);
        run_input(x, "power-two-below");

        mpfr_set_ui_2exp(x, 1, e, MPFR_RNDN);
        mpfr_nextabove(x);
        run_input(x, "power-two-above");
    }

    mpfr_clear(x);
}

static void test_random_inputs(void)
{
    gmp_randstate_t state;
    gmp_randinit_mt(state);
    gmp_randseed_ui(state, 0x6a09e667UL);

    mpfr_t x;
    mpfr_init2(x, INPUT_PREC);

    for (unsigned int i = 0; i < RANDOM_CASES; ++i) {
        /* Uniform random mantissa in [1, 2). */
        mpfr_urandomb(x, state);
        mpfr_add_ui(x, x, 1, MPFR_RNDN);

        /* Spread inputs over a broad exponent range. */
        long e = (long)(gmp_urandomb_ui(state, 11)) - 1024;
        mpfr_mul_2si(x, x, e, MPFR_RNDN);

        run_input(x, "random");
    }

    mpfr_clear(x);
    gmp_randclear(state);
}

int main(void)
{
    printf("===== PocketBignum pbf_log vs MPFR =====\n");
    printf("Input precision: %d bits\n", INPUT_PREC);
    printf("Reference precision: %d bits\n", REF_PREC);
    printf("Random inputs: %d\n\n", RANDOM_CASES);

    test_near_one();
    test_powers_of_two();
    test_random_inputs();

    printf("\n===== SUMMARY =====\n");
    printf("Attempts:    %lu\n", attempts);
    printf("Compared:    %lu\n", comparisons);
    printf("Uncertified: %lu\n", uncertified);
    printf("Failures:    %lu\n", failures);

    return (uncertified || failures || comparisons != attempts)
        ? EXIT_FAILURE : EXIT_SUCCESS;
}

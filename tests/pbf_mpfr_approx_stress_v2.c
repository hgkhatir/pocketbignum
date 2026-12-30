#include <gmp.h>
#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define WP 256
#define INPUT_PREC 320
#define REF_PREC 2048
#define RANDOM_CASES 5000

static unsigned long log_count, exp_count;
static unsigned long failures;
static mpfr_t worst_log, worst_exp;

/* Exact MPFR -> PBF conversion through binary significand syntax. */
static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);
    char *input;
    size_t len, ndigits;
    long shift;
    int ret;

    if (!digits) return -1;

    len = strlen(digits);
    ndigits = len;
    if (digits[0] == '-' || digits[0] == '+') ndigits--;

    input = malloc(len + 40);
    if (!input) {
        mpfr_free_str(digits);
        return -1;
    }

    shift = (long)e - (long)ndigits;
    snprintf(input, len + 40, "%sp%ld", digits, shift);
    ret = pbf_set_str(dst, input, 2, PBF_RNDN);

    free(input);
    mpfr_free_str(digits);
    return ret;
}

/* Exact PBF -> MPFR conversion through binary significand syntax. */
static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *digits = pbf_get_str(NULL, &e, 2,
                               (size_t)pbf_get_prec(src), src, PBF_RNDN);
    size_t n;
    long shift;
    int ret;

    if (!digits) return -1;

    ret = mpfr_set_str(dst, digits, 2, MPFR_RNDN);
    if (ret == 0) {
        n = strlen(digits);
        if (digits[0] == '-' || digits[0] == '+') n--;
        shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(digits);
    return ret;
}

/*
 * Verify:
 *   |approx - exact| / |exact| <= 2^(c - WP)
 *
 * exact is calculated by MPFR from the exact PBF input.
 */
static int check_bound(
    const char *name,
    unsigned long index,
    long c,
    mpfr_srcptr approx,
    mpfr_srcptr exact,
    mpfr_ptr worst)
{
    mpfr_t err, denom, ratio, bound, normalized;
    int failed;

    mpfr_inits2(REF_PREC, err, denom, ratio, bound, normalized,
                (mpfr_ptr)0);

    mpfr_sub(err, approx, exact, MPFR_RNDN);
    mpfr_abs(err, err, MPFR_RNDN);
    mpfr_abs(denom, exact, MPFR_RNDN);

    if (mpfr_zero_p(denom)) {
        fprintf(stderr, "%s[%lu]: zero reference result\n", name, index);
        failures++;
        mpfr_clears(err, denom, ratio, bound, normalized, (mpfr_ptr)0);
        return 0;
    }

    mpfr_div(ratio, err, denom, MPFR_RNDN);
    mpfr_set_ui(bound, 1, MPFR_RNDN);
    mpfr_mul_2si(bound, bound, c - WP, MPFR_RNDN);
    mpfr_div(normalized, ratio, bound, MPFR_RNDN);

    if (mpfr_cmp(normalized, worst) > 0)
        mpfr_set(worst, normalized, MPFR_RNDN);

    failed = mpfr_cmp(ratio, bound) > 0;

    if (failed) {
        fprintf(stderr,
                "FAIL %s[%lu]: c=%ld, relative error exceeds bound\n",
                name, index, c);
        if (failures < 20) {
            mpfr_printf("  relative error = %.8Re\n", ratio);
            mpfr_printf("  reported bound = %.8Re\n", bound);
        }
        failures++;
    }

    mpfr_clears(err, denom, ratio, bound, normalized, (mpfr_ptr)0);
    return !failed;
}

static int test_log_input(
    const char *name,
    unsigned long index,
    mpfr_srcptr input,
    pbf_ptr x,
    pbf_ptr result,
    mpfr_ptr recovered,
    mpfr_ptr approx,
    mpfr_ptr exact)
{
    long c;

    if (mpfr_sgn(input) <= 0 || mpfr_cmp_ui(input, 1) == 0) {
        fprintf(stderr, "Invalid log test input: %s[%lu]\n", name, index);
        failures++;
        return 0;
    }

    if (mpfr_to_pbf(x, input) != 0 ||
        pbf_to_mpfr(recovered, x) != 0 ||
        !mpfr_equal_p(input, recovered)) {
        fprintf(stderr, "LOG conversion failure: %s[%lu]\n", name, index);
        failures++;
        return 0;
    }

    mpfr_log(exact, recovered, MPFR_RNDN);

    c = pbf_log_approx(result, pbf_view_of(x), WP);

    if (pbf_to_mpfr(approx, result) != 0) {
        fprintf(stderr, "LOG result conversion failure: %s[%lu]\n",
                name, index);
        failures++;
        return 0;
    }

    log_count++;
    return check_bound("log", index, c, approx, exact, worst_log);
}

static long exp_reduce_index(double td)
{
    return (long)floor(td / 0.69314718055994530942 + 0.5);
}

static int test_exp_input(
    const char *name,
    unsigned long index,
    mpfr_srcptr input,
    pbf_ptr x,
    pbf_ptr result,
    mpfr_ptr recovered,
    mpfr_ptr approx,
    mpfr_ptr exact)
{
    long c;

    if (mpfr_cmp_d(input, -174.845) < 0 ||
        mpfr_cmp_ui(input, 0) > 0) {
        fprintf(stderr, "Invalid exp test input: %s[%lu]\n", name, index);
        failures++;
        return 0;
    }

    if (mpfr_to_pbf(x, input) != 0 ||
        pbf_to_mpfr(recovered, x) != 0 ||
        !mpfr_equal_p(input, recovered)) {
        fprintf(stderr, "EXP conversion failure: %s[%lu]\n", name, index);
        failures++;
        return 0;
    }

    mpfr_exp(exact, recovered, MPFR_RNDN);

    c = pbf_exp_approx(result, x, WP);

    if (pbf_to_mpfr(approx, result) != 0) {
        fprintf(stderr, "EXP result conversion failure: %s[%lu]\n",
                name, index);
        failures++;
        return 0;
    }

    exp_count++;
    return check_bound("exp", index, c, approx, exact, worst_exp);
}

int main(void)
{
    gmp_randstate_t rng;
    pbf_t x, result;
    mpfr_t input, recovered, approx, exact, delta, scale, center, candidate;
    unsigned long index = 0;

    failures = 0;
    mpfr_inits2(REF_PREC, worst_log, worst_exp, (mpfr_ptr)0);
    mpfr_set_zero(worst_log, 0);
    mpfr_set_zero(worst_exp, 0);

    gmp_randinit_mt(rng);
    gmp_randseed_ui(rng, 0x5A17C0DEUL);

    pbf_init2(x, INPUT_PREC);
    pbf_init2(result, WP);

    mpfr_init2(input, INPUT_PREC);
    mpfr_init2(delta, INPUT_PREC);
    mpfr_init2(center, INPUT_PREC);
    mpfr_init2(candidate, INPUT_PREC);

    mpfr_init2(recovered, REF_PREC);
    mpfr_init2(approx, REF_PREC);
    mpfr_init2(exact, REF_PREC);
    mpfr_init2(scale, INPUT_PREC);

    mpfr_set_str(scale, "174.845", 10, MPFR_RNDN);

    /* ------------------------------------------------------------ */
    /* LOG: near-one adversarial inputs                              */
    /* ------------------------------------------------------------ */

    printf("===== LOG NEAR-ONE INPUTS =====\n");

    for (unsigned long k = 1; k < INPUT_PREC; k++) {
        mpfr_set_ui(input, 1, MPFR_RNDN);
        mpfr_set_ui(delta, 1, MPFR_RNDN);
        mpfr_div_2ui(delta, delta, k, MPFR_RNDN);

        mpfr_sub(input, input, delta, MPFR_RNDN);
        test_log_input("near-one-below", index++, input,
                       x, result, recovered, approx, exact);

        mpfr_set_ui(input, 1, MPFR_RNDN);
        mpfr_add(input, input, delta, MPFR_RNDN);
        test_log_input("near-one-above", index++, input,
                       x, result, recovered, approx, exact);
    }

    /* ------------------------------------------------------------ */
    /* LOG: random values in [2^-126, 1)                            */
    /* ------------------------------------------------------------ */

    printf("===== LOG RANDOM INPUTS =====\n");

    for (unsigned long i = 0; i < RANDOM_CASES; i++) {
        unsigned long e = gmp_urandomb_ui(rng, 7) % 126;

        /* Mantissa in [0.5, 1). */
        mpfr_urandomb(input, rng);
        mpfr_div_2ui(input, input, 1, MPFR_RNDN);
        mpfr_add_d(input, input, 0.5, MPFR_RNDN);
        mpfr_div_2ui(input, input, e, MPFR_RNDN);

        test_log_input("random", index++, input,
                       x, result, recovered, approx, exact);
    }

    /* ------------------------------------------------------------ */
    /* EXP: range-reduction boundaries                              */
    /* ------------------------------------------------------------ */

    printf("===== EXP RANGE-REDUCTION BOUNDARIES =====\n");

    for (long k = -252; k <= -1; k++) {
        /*
         * Boundary at (k + 0.5) * ln(2).
         * Neighbors are taken at INPUT_PREC, not REF_PREC.
         */
        mpfr_const_log2(center, MPFR_RNDN);
        mpfr_mul_si(center, center, 2 * k + 1, MPFR_RNDN);
        mpfr_div_2ui(center, center, 1, MPFR_RNDN);

        for (int side = -1; side <= 1; side++) {
            mpfr_set(candidate, center, MPFR_RNDN);

            if (side < 0) mpfr_nextbelow(candidate);
            if (side > 0) mpfr_nextabove(candidate);

            if (mpfr_cmp_d(candidate, -174.845) < 0 ||
                mpfr_cmp_ui(candidate, 0) > 0)
                continue;

            test_exp_input("range-boundary", index++, candidate,
                           x, result, recovered, approx, exact);
        }
    }

    /* ------------------------------------------------------------ */
    /* EXP: random values in [-174.845, 0)                           */
    /* ------------------------------------------------------------ */

    printf("===== EXP RANDOM INPUTS =====\n");

    for (unsigned long i = 0; i < RANDOM_CASES; i++) {
        mpfr_urandomb(input, rng);
        mpfr_mul(input, input, scale, MPFR_RNDN);
        mpfr_neg(input, input, MPFR_RNDN);

        test_exp_input("random", index++, input,
                       x, result, recovered, approx, exact);
    }



    /* ------------------------------------------------------------ */
    /* EXP: actual binary64 range-reduction transitions             */
    /* ------------------------------------------------------------ */

    printf("===== EXP BINARY64 TRANSITIONS =====\n");

    for (long k = -252; k <= -1; k++) {
        double probe;
        double lo, hi;
        long steps;
        int found = 0;

        /*
         * Approximate transition location. Search using the exact
         * binary64 expression used by pbf_exp_approx().
         */
        probe = ((double)k + 0.5) * 0.69314718055994530942;

        /*
         * Find adjacent doubles such that:
         *
         *   reduce(lo) == k
         *   reduce(hi) == k + 1
         *
         * nextafter() makes the search operate on adjacent doubles.
         */
        for (steps = 0; steps < 512; steps++) {
            double next = nextafter(probe, INFINITY);
            long current_n = exp_reduce_index(probe);
            long next_n = exp_reduce_index(next);

            if (current_n == k && next_n == k + 1) {
                lo = probe;
                hi = next;
                found = 1;
                break;
            }

            if (current_n > k) {
                probe = nextafter(probe, -INFINITY);
            } else {
                probe = next;
            }
        }

        if (!found) {
            fprintf(stderr,
                    "Could not locate binary64 transition k=%ld\n", k);
            failures++;
            continue;
        }

        /*
         * Confirm that the discovered doubles really straddle
         * the intended transition.
         */
        if (exp_reduce_index(lo) != k ||
            exp_reduce_index(hi) != k + 1) {
            fprintf(stderr,
                    "Invalid binary64 transition k=%ld\n", k);
            failures++;
            continue;
        }

        /*
         * Construct the exact midpoint between adjacent doubles.
         * At INPUT_PREC this midpoint is exactly representable.
         */
        mpfr_set_d(center, lo, MPFR_RNDN);
        mpfr_set_d(candidate, hi, MPFR_RNDN);
        mpfr_add(center, center, candidate, MPFR_RNDN);
        mpfr_div_2ui(center, center, 1, MPFR_RNDN);

        /*
         * Test:
         *   midpoint - 1 input ULP
         *   exact midpoint
         *   midpoint + 1 input ULP
         *
         * Also test the two adjacent binary64 values themselves.
         */
        for (int side = -1; side <= 1; side++) {
            double expected_double;
            double actual_double;
            long expected_n;
            long actual_n;

            mpfr_set(candidate, center, MPFR_RNDN);

            if (side < 0)
                mpfr_nextbelow(candidate);
            else if (side > 0)
                mpfr_nextabove(candidate);

            if (mpfr_cmp_d(candidate, -174.845) < 0 ||
                mpfr_cmp_ui(candidate, 0) > 0)
                continue;

            expected_double = mpfr_get_d(candidate, MPFR_RNDN);
            expected_n = exp_reduce_index(expected_double);

            if (mpfr_to_pbf(x, candidate) != 0) {
                fprintf(stderr,
                        "EXP transition conversion failure k=%ld side=%d\n",
                        k, side);
                failures++;
                continue;
            }

            actual_double = pbf_get_d(x, PBF_RNDN);
            actual_n = exp_reduce_index(actual_double);

            if (actual_double != expected_double) {
                fprintf(stderr,
                        "EXP binary64 conversion mismatch "
                        "k=%ld side=%d\n", k, side);
                failures++;
                continue;
            }

            if (actual_n != expected_n) {
                fprintf(stderr,
                        "EXP reduction index mismatch "
                        "k=%ld side=%d expected=%ld actual=%ld\n",
                        k, side, expected_n, actual_n);
                failures++;
                continue;
            }

            if (side < 0 && actual_n != k) {
                fprintf(stderr,
                        "EXP lower midpoint neighbor selected wrong n "
                        "k=%ld actual=%ld\n", k, actual_n);
                failures++;
            }

            if (side > 0 && actual_n != k + 1) {
                fprintf(stderr,
                        "EXP upper midpoint neighbor selected wrong n "
                        "k=%ld actual=%ld\n", k, actual_n);
                failures++;
            }

            test_exp_input("binary64-transition", index++, candidate,
                           x, result, recovered, approx, exact);
        }

        /*
         * Explicitly test the two adjacent binary64 values.
         */
        for (int side = 0; side < 2; side++) {
            double d = side == 0 ? lo : hi;

            mpfr_set_d(candidate, d, MPFR_RNDN);

            test_exp_input("binary64-adjacent", index++, candidate,
                           x, result, recovered, approx, exact);
        }
    }


    printf("\n===== SUMMARY =====\n");
    printf("LOG cases: %lu\n", log_count);
    printf("EXP cases: %lu\n", exp_count);
    printf("Failures:  %lu\n", failures);

    printf("\nWorst LOG error / reported bound: ");
    mpfr_printf("%.8Re\n", worst_log);

    printf("Worst EXP error / reported bound: ");
    mpfr_printf("%.8Re\n", worst_exp);

    pbf_clear(x);
    pbf_clear(result);
    pbf_free_cache();

    mpfr_clears(input, recovered, approx, exact, delta, scale,
                center, candidate, worst_log, worst_exp, (mpfr_ptr)0);

    gmp_randclear(rng);

    return failures ? 1 : 0;
}

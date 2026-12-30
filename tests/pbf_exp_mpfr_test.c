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
    { "RNDD", MPFR_RNDD, PBF_RNDD },
    { "RNDA", MPFR_RNDA, PBF_RNDA },
    { "RNDF",  MPFR_RNDN, PBF_RNDF },
    { "RNDNA", MPFR_RNDN, PBF_RNDNA },
};

static unsigned failures;
static unsigned comparisons;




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

/* Exact PBF -> MPFR conversion at sufficient destination precision. */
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
    const char *case_name,
    pbf_prec_t precision,
    const rounding_mode *mode)
{
    pbf_t px, result;
    mpfr_t reference, converted;

    pbf_init2(px, INPUT_PREC);
    pbf_init2(result, precision);

    mpfr_init2(reference, REF_PREC);
    mpfr_init2(converted, REF_PREC);

    if (mpfr_to_pbf(px, input) != 0) {
        printf("FAIL input conversion: %s\n", case_name);
        failures++;
        goto cleanup;
    }

    mpfr_set_prec(reference, (mpfr_prec_t)precision);

    int mpfr_tern = mpfr_exp(reference, input, mode->mpfr);
    int pbf_tern = pbf_exp(result, px, mode->pbf);

    int conversion = pbf_to_mpfr(converted, result);
    int equal = conversion == 0 &&
                mpfr_equal_p(reference, converted);

    comparisons++;

    if (!equal || pbf_tern != mpfr_tern) {
        mpfr_exp_t er = 0, ec = 0;
        pbf_exp_t ep = 0;

        char *rs = mpfr_get_str(NULL, &er, 2, 0,
                                reference, MPFR_RNDN);
        char *cs = mpfr_get_str(NULL, &ec, 2, 0,
                                converted, MPFR_RNDN);
        char *ps = pbf_get_str(NULL, &ep, 2,
                               (size_t)pbf_get_prec(result),
                               result, PBF_RNDN);

        printf("\nDIAGNOSTIC %s / %s\n", case_name, mode->name);
        printf("input: ");
        mpfr_printf("%.30Re\n", input);
        printf("PBF result exponent: %ld\n", (long)ep);
        printf("MPFR reference exponent: %ld\n", (long)er);
        printf("MPFR converted exponent: %ld\n", (long)ec);
        printf("PBF ternary=%d MPFR ternary=%d conversion=%d\n",
               pbf_tern, mpfr_tern, conversion);
        printf("PBF result:      %s\n", ps ? ps : "(null)");
        printf("MPFR reference:  %s\n", rs ? rs : "(null)");
        printf("MPFR converted:  %s\n", cs ? cs : "(null)");

        if (ps) pbf_free_str(ps);
        if (rs) mpfr_free_str(rs);
        if (cs) mpfr_free_str(cs);

        printf("FAIL %-24s precision=%ld mode=%s "
               "ternary(PBF=%d MPFR=%d) equal=%d\n",
               case_name, (long)precision, mode->name,
               pbf_tern, mpfr_tern, equal);
        failures++;
    }

cleanup:
    mpfr_clear(converted);
    mpfr_clear(reference);
    pbf_clear(result);
    pbf_clear(px);
}

static void check_input(const char *name, const char *value)
{
    static const pbf_prec_t precisions[] = {
        2, 3, 24, 53, 128, 256, 512
    };

    mpfr_t input;
    mpfr_init2(input, INPUT_PREC);

    if (mpfr_set_str(input, value, 10, MPFR_RNDN) != 0) {
        printf("FAIL constructing input: %s (%s)\n", name, value);
        failures++;
        mpfr_clear(input);
        return;
    }

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]);
         ++pi) {
        for (size_t mi = 0;
             mi < sizeof(modes) / sizeof(modes[0]);
             ++mi) {
            check_one(input, name, precisions[pi], &modes[mi]);
        }
    }

    mpfr_clear(input);
}

static void check_power_of_two(int sign, long exponent)
{
    static const pbf_prec_t precisions[] = {
        53, 128, 256
    };

    mpfr_t input;
    mpfr_init2(input, INPUT_PREC);

    mpfr_set_ui_2exp(input, 1, exponent, MPFR_RNDN);
    if (sign < 0)
        mpfr_neg(input, input, MPFR_RNDN);

    char name[80];
    snprintf(name, sizeof(name), "%s2^%ld",
             sign < 0 ? "-" : "+", exponent);

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]);
         ++pi) {
        for (size_t mi = 0;
             mi < sizeof(modes) / sizeof(modes[0]);
             ++mi) {
            check_one(input, name, precisions[pi], &modes[mi]);
        }
    }

    mpfr_clear(input);
}



/* hassan: Verify that pbf_exp supports in-place operation. */
static void check_alias(
    mpfr_srcptr input,
    const char *case_name,
    pbf_prec_t precision,
    const rounding_mode *mode)
{
    pbf_t x, separate;
    mpfr_t reference, converted;

    pbf_init2(x, precision);
    pbf_init2(separate, precision);
    mpfr_init2(reference, precision);
    mpfr_init2(converted, REF_PREC);

    if (mpfr_to_pbf(x, input) != 0) {
        printf("FAIL alias input conversion: %s\n", case_name);
        failures++;
        goto cleanup;
    }

    int expected = mpfr_exp(reference, input, mode->mpfr);
    int separate_tern = pbf_exp(separate, x, mode->pbf);

    /* Reinitialize x with the original input before the in-place call. */
    if (mpfr_to_pbf(x, input) != 0) {
        printf("FAIL alias input reset: %s\n", case_name);
        failures++;
        goto cleanup;
    }

    int alias_tern = pbf_exp(x, x, mode->pbf);

    int conversion = pbf_to_mpfr(converted, x);
    int equal_reference = conversion == 0 &&
                          mpfr_equal_p(reference, converted);
    int equal_separate = pbf_cmp(x, separate) == 0;

    comparisons++;

    if (!equal_reference || !equal_separate ||
        alias_tern != expected || alias_tern != separate_tern) {
        printf("FAIL alias %-20s precision=%ld mode=%s "
               "alias=%d separate=%d MPFR=%d "
               "reference_equal=%d separate_equal=%d\n",
               case_name, (long)precision, mode->name,
               alias_tern, separate_tern, expected,
               equal_reference, equal_separate);
        failures++;
    }

cleanup:
    mpfr_clear(converted);
    mpfr_clear(reference);
    pbf_clear(separate);
    pbf_clear(x);
}


/* hassan: Deterministic randomized differential and alias coverage. */
static uint64_t random_state = UINT64_C(0x6a09e667f3bcc909);

static uint64_t next_random(void)
{
    random_state ^= random_state >> 12;
    random_state ^= random_state << 25;
    random_state ^= random_state >> 27;
    return random_state * UINT64_C(0x2545f4914f6cdd1d);
}

static void check_randomized(void)
{
    static const pbf_prec_t precisions[] = { 53, 128, 256, 512 };

    mpfr_t input;
    mpfr_init2(input, INPUT_PREC);

    for (unsigned i = 0; i < 250; ++i) {
        uint64_t bits = next_random();
        long exponent = (long)(next_random() % 61) - 30;
        int sign = (bits & 1) ? 1 : -1;

        mpz_t z;
        mpz_init(z);

        mpz_import(z, 1, 1, sizeof(bits), 0, 0, &bits);
        mpfr_set_z(input, z, MPFR_RNDN);
        mpz_clear(z);

        mpfr_div_2ui(input, input, 64, MPFR_RNDN);
        mpfr_mul_2si(input, input, exponent, MPFR_RNDN);

        if (sign < 0)
            mpfr_neg(input, input, MPFR_RNDN);

        char name[64];
        snprintf(name, sizeof(name), "random-%u", i);

        for (size_t pi = 0;
             pi < sizeof(precisions) / sizeof(precisions[0]);
             ++pi) {
            for (size_t mi = 0;
                 mi < sizeof(modes) / sizeof(modes[0]);
                 ++mi) {
                check_one(input, name, precisions[pi], &modes[mi]);

                if (pi == 1)
                    check_alias(input, name, precisions[pi], &modes[mi]);
            }
        }
    }

    mpfr_clear(input);
}

/* hassan: Special-value, signed-zero, and in-place exponential tests. */
static void check_special_values(void)
{
    struct special_case {
        const char *name;
        int kind;       /* 0 = NaN, 1 = infinity, 2 = zero */
        int sign;
    };

    static const struct special_case cases[] = {
        { "NaN",          0,  1 },
        { "+infinity",    1,  1 },
        { "-infinity",    1, -1 },
        { "+zero",        2,  1 },
        { "-zero",        2, -1 }
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const struct special_case *c = &cases[i];

        pbf_t px, result;
        mpfr_t input, reference;

        pbf_init2(px, 128);
        pbf_init2(result, 128);
        mpfr_init2(input, 128);
        mpfr_init2(reference, 128);

        if (c->kind == 0) {
            pbf_set_nan(px);
            mpfr_set_nan(input);
        } else if (c->kind == 1) {
            pbf_set_inf(px, c->sign);
            mpfr_set_inf(input, c->sign);
        } else {
            pbf_set_zero(px, c->sign);
            mpfr_set_zero(input, c->sign);
        }

        mpfr_exp(reference, input, MPFR_RNDN);

        int expected = 0;
        int separate_tern = pbf_exp(result, px, PBF_RNDN);

        int separate_ok;
        if (c->kind == 0) {
            separate_ok = pbf_nan_p(result) && mpfr_nan_p(reference);
        } else if (c->kind == 1 && c->sign > 0) {
            separate_ok = pbf_inf_p(result) &&
                          !pbf_signbit(result) &&
                          mpfr_inf_p(reference) &&
                          !mpfr_signbit(reference);
        } else if (c->kind == 1) {
            separate_ok = pbf_zero_p(result) &&
                          !pbf_signbit(result) &&
                          mpfr_zero_p(reference) &&
                          !mpfr_signbit(reference);
        } else {
            separate_ok = pbf_cmp_ui(result, 1) == 0 &&
                          mpfr_cmp_ui(reference, 1) == 0;
        }

        /* Verify in-place behavior independently. */
        int alias_tern = pbf_exp(px, px, PBF_RNDN);

        int alias_ok;
        if (c->kind == 0) {
            alias_ok = pbf_nan_p(px);
        } else if (c->kind == 1 && c->sign > 0) {
            alias_ok = pbf_inf_p(px) && !pbf_signbit(px);
        } else if (c->kind == 1) {
            alias_ok = pbf_zero_p(px) && !pbf_signbit(px);
        } else {
            alias_ok = pbf_cmp_ui(px, 1) == 0;
        }

        comparisons += 2;

        if (separate_tern != expected || alias_tern != expected ||
            !separate_ok || !alias_ok) {
            printf("FAIL special %-12s separate=%d alias=%d "
                   "separate_ok=%d alias_ok=%d\n",
                   c->name, separate_tern, alias_tern,
                   separate_ok, alias_ok);
            failures++;
        }

        mpfr_clear(reference);
        mpfr_clear(input);
        pbf_clear(result);
        pbf_clear(px);
    }
}




/* hassan: Unsupported rounding values must follow pbf_round()'s
 * nearest-rounding fallback on ordinary, overflow, underflow, and
 * special-value paths.
 */
static void check_invalid_rounding_modes(void)
{
    static const struct {
        const char *name;
        int kind;       /* 0 = finite decimal, 1 = positive power, 2 = negative power */
    } cases[] = {
        { "ordinary", 0 },
        { "overflow", 1 },
        { "underflow", 2 }
    };

    static const pbf_rnd_t invalid_modes[] = {
        (pbf_rnd_t)6,
        (pbf_rnd_t)-2,
        (pbf_rnd_t)12345
    };

    pbf_t x, expected, actual;
    pbf_init2(x, 128);
    pbf_init2(expected, 128);
    pbf_init2(actual, 128);

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const char *input =
            cases[i].kind == 0 ? "0.125" :
            cases[i].kind == 1 ? "2147483648" :
                                 "-2147483648";

        if (pbf_set_str(x, input, 10, PBF_RNDN) != 0) {
            printf("FAIL invalid-rounding test input: %s\\n", input);
            failures++;
            continue;
        }

        int expected_tern = pbf_exp(expected, x, PBF_RNDN);

        for (size_t j = 0;
             j < sizeof(invalid_modes) / sizeof(invalid_modes[0]); ++j) {
            int actual_tern = pbf_exp(actual, x, invalid_modes[j]);
            int equal;

            if (pbf_nan_p(expected))
                equal = pbf_nan_p(actual);
            else
                equal = pbf_cmp(expected, actual) == 0;

            comparisons++;
            if (actual_tern != expected_tern || !equal) {
                printf("FAIL invalid rounding %-10s mode=%d "
                       "expected_tern=%d actual_tern=%d equal=%d\n",
                       cases[i].name, (int)invalid_modes[j],
                       expected_tern, actual_tern, equal);
                failures++;
            }
        }
    }

    /* Include NaN and both infinities. */
    for (int kind = 0; kind < 3; ++kind) {
        if (kind == 0)
            pbf_set_nan(x);
        else
            pbf_set_inf(x, kind == 1 ? 1 : -1);

        int expected_tern = pbf_exp(expected, x, PBF_RNDN);

        for (size_t j = 0;
             j < sizeof(invalid_modes) / sizeof(invalid_modes[0]); ++j) {
            int actual_tern = pbf_exp(actual, x, invalid_modes[j]);
            int equal = pbf_nan_p(expected) ? pbf_nan_p(actual) :
                        pbf_cmp(expected, actual) == 0;

            comparisons++;
            if (actual_tern != expected_tern || !equal) {
                printf("FAIL invalid rounding special kind=%d mode=%d\n",
                       kind, (int)invalid_modes[j]);
                failures++;
            }
        }
    }

    pbf_clear(actual);
    pbf_clear(expected);
    pbf_clear(x);
}





/* hassan: MPFR differential tests around exp output exponent boundaries. */
static void check_output_boundaries(void)
{
    static const pbf_prec_t precisions[] = {
        53, 128, 256, 512
    };

    static const unsigned offset_bits[] = {
        20, 100, 250, 330
    };

    mpfr_t ln2, center, offset, input;
    mpfr_inits2(INPUT_PREC, ln2, center, offset, input, (mpfr_ptr)0);

    mpfr_const_log2(ln2, MPFR_RNDN);

    for (int boundary = 0; boundary < 2; ++boundary) {
        long multiplier = boundary == 0
            ? (long)PBF_EMAX + 1
            : (long)PBF_EMIN - 1;

        mpfr_mul_si(center, ln2, multiplier, MPFR_RNDN);

        for (size_t oi = 0;
             oi < sizeof(offset_bits) / sizeof(offset_bits[0]);
             ++oi) {
            unsigned k = offset_bits[oi];

            mpfr_set_ui_2exp(offset, 1, -(mpfr_exp_t)k, MPFR_RNDN);

            for (int direction = -1; direction <= 1; ++direction) {
                if (direction < 0)
                    mpfr_sub(input, center, offset, MPFR_RNDN);
                else if (direction > 0)
                    mpfr_add(input, center, offset, MPFR_RNDN);
                else
                    mpfr_set(input, center, MPFR_RNDN);

                char name[100];
                snprintf(name, sizeof(name),
                         "%s-boundary offset=2^-%u direction=%+d",
                         boundary == 0 ? "overflow" : "underflow",
                         k, direction);

                for (size_t pi = 0;
                     pi < sizeof(precisions) / sizeof(precisions[0]);
                     ++pi) {
                    for (size_t mi = 0;
                         mi < sizeof(modes) / sizeof(modes[0]);
                         ++mi) {
                        check_one(input, name,
                                  precisions[pi], &modes[mi]);
                    }
                }
            }
        }
    }

    mpfr_clears(input, offset, center, ln2, (mpfr_ptr)0);
}

int main(void)
{
    mpfr_exp_t old_emin = mpfr_get_emin();
    mpfr_exp_t old_emax = mpfr_get_emax();

    if (mpfr_set_emax((mpfr_exp_t)PBF_EMAX) != 0 ||
        mpfr_set_emin((mpfr_exp_t)PBF_EMIN) != 0) {
        fprintf(stderr, "Could not configure MPFR exponent range\n");
        return 1;
    }

    printf("\n===== SPECIAL VALUES =====\n");
    check_special_values();
    check_invalid_rounding_modes();

    printf("PocketBignum exponent range: [%ld, %ld]\n",
           (long)PBF_EMIN, (long)PBF_EMAX);

    printf("\n===== DECIMAL INPUTS =====\n");

    static const struct {
        const char *name;
        const char *value;
    } decimal_cases[] = {
        { "zero", "0" },
        { "tiny positive", "1e-100" },
        { "tiny negative", "-1e-100" },
        { "near zero positive", "1e-20" },
        { "near zero negative", "-1e-20" },
        { "positive small", "0.125" },
        { "negative small", "-0.125" },
        { "positive half", "0.5" },
        { "negative half", "-0.5" },
        { "positive one", "1" },
        { "negative one", "-1" },
        { "positive 1.5", "1.5" },
        { "negative 1.5", "-1.5" },
        { "positive two", "2" },
        { "negative two", "-2" },
        { "positive four", "4" },
        { "negative four", "-4" },
        { "positive ten", "10" },
        { "negative ten", "-10" },
        { "positive hundred", "100" },
        { "negative hundred", "-100" },
        { "positive thousand", "1000" },
        { "negative thousand", "-1000" },
        { "positive large", "1000000" },
        { "negative large", "-1000000" }
    };

    for (size_t i = 0;
         i < sizeof(decimal_cases) / sizeof(decimal_cases[0]);
         ++i) {
        check_input(decimal_cases[i].name, decimal_cases[i].value);
    }

    printf("\n===== RANGE-REDUCTION BOUNDARIES =====\n");

    for (long e = -2; e <= 5; ++e) {
        check_power_of_two(1, e - 1);
        check_power_of_two(-1, e - 1);
    }


    printf("\n===== OUTPUT OVERFLOW/UNDERFLOW BOUNDARIES =====\n");
    check_output_boundaries();


    printf("\n===== EXPONENT EXTREMES =====\n");

    check_power_of_two(1, 29);
    check_power_of_two(-1, 29);
    check_power_of_two(1, 30);
    check_power_of_two(-1, 30);
    check_power_of_two(1, 31);
    check_power_of_two(-1, 31);


    printf("\n===== RANDOMIZED INPUTS AND ALIASING =====\n");
    check_randomized();


    if (mpfr_set_emin(old_emin) != 0 ||
        mpfr_set_emax(old_emax) != 0) {
        fprintf(stderr, "WARNING: could not restore MPFR exponent range\n");
        failures++;
    }

    pbf_free_cache();

    printf("\n===== SUMMARY =====\n");
    printf("Comparisons: %u\n", comparisons);
    printf("Failures:    %u\n", failures);

    return failures ? 1 : 0;
}

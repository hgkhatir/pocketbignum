#include <gmp.h>
#include <mpfr.h>
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <string.h>
#include <limits.h>

static const pbf_rnd_t pbf_modes[] = {
    PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA
};

static const mpfr_rnd_t mpfr_modes[] = {
    MPFR_RNDN, MPFR_RNDZ, MPFR_RNDU, MPFR_RNDD, MPFR_RNDA
};

static unsigned checks, failures;

static int sign_of(int x)
{
    return (x > 0) - (x < 0);
}

static int same_value(pbf_srcptr p, mpfr_srcptr m)
{
    if (pbf_nan_p(p)) return mpfr_nan_p(m);
    if (pbf_inf_p(p))
        return mpfr_inf_p(m) &&
               pbf_signbit(p) == (mpfr_signbit(m) != 0);

    if (pbf_zero_p(p))
        return mpfr_zero_p(m) &&
               pbf_signbit(p) == (mpfr_signbit(m) != 0);

    if (!mpfr_number_p(m))
        return 0;

    pbf_exp_t pe = 0;
    mpfr_exp_t me = 0;

    char *ps = pbf_get_str(NULL, &pe, 2,
                           (size_t)pbf_get_prec(p), p, PBF_RNDN);
    char *ms = mpfr_get_str(NULL, &me, 2,
                            (size_t)mpfr_get_prec(m), m, MPFR_RNDN);

    int equal = ps && ms && pe == me && strcmp(ps, ms) == 0;

    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);

    return equal;
}

static void record(const char *name, int pr, int mr,
                   pbf_srcptr p, mpfr_srcptr m)
{
    int value_ok = same_value(p, m);
    int ternary_ok = sign_of(pr) == sign_of(mr);

    checks++;

    if (!value_ok || !ternary_ok) {
        failures++;
        printf("FAIL: %s: value=%s ternary=%s (PBF=%d MPFR=%d)\n",
               name,
               value_ok ? "OK" : "MISMATCH",
               ternary_ok ? "OK" : "MISMATCH",
               pr, mr);
    }
}

static int set_input(pbf_ptr p, mpfr_ptr m, const char *s)
{
    int a = pbf_set_str(p, s, 10, PBF_RNDN);
    int b = mpfr_set_str(m, s, 10, MPFR_RNDN);
    return a == 0 && b == 0;
}

static void test_scaling_value(const char *input, long shift,
                               unsigned long ushift, int alias)
{
    pbf_t p, r;
    mpfr_t m, mr;

    pbf_init2(p, 128);
    pbf_init2(r, 128);
    mpfr_init2(m, 128);
    mpfr_init2(mr, 128);

    if (!set_input(p, m, input)) {
        printf("INPUT FAILURE: %s\n", input);
        failures++;
        checks++;
        goto done;
    }

    for (size_t k = 0; k < sizeof(pbf_modes) / sizeof(pbf_modes[0]); k++) {
        pbf_ptr dst = alias ? p : r;
        mpfr_ptr mdst = alias ? m : mr;

        if (!alias) {
            pbf_set(r, p, PBF_RNDN);
            mpfr_set(mr, m, MPFR_RNDN);
        }

        int pr = pbf_mul_2si(dst, p, shift, pbf_modes[k]);
        int mrtn = mpfr_mul_2si(mdst, m, shift, mpfr_modes[k]);
        record("mul_2si", pr, mrtn, dst, mdst);

        if (!alias) {
            pbf_set(r, p, PBF_RNDN);
            mpfr_set(mr, m, MPFR_RNDN);
        }

        pr = pbf_mul_2ui(dst, p, ushift, pbf_modes[k]);
        mrtn = mpfr_mul_2ui(mdst, m, ushift, mpfr_modes[k]);
        record("mul_2ui", pr, mrtn, dst, mdst);

        if (!alias) {
            pbf_set(r, p, PBF_RNDN);
            mpfr_set(mr, m, MPFR_RNDN);
        }

        pr = pbf_div_2ui(dst, p, ushift, pbf_modes[k]);
        mrtn = mpfr_div_2ui(mdst, m, ushift, mpfr_modes[k]);
        record("div_2ui", pr, mrtn, dst, mdst);
    }

done:
    pbf_clear(p);
    pbf_clear(r);
    mpfr_clear(m);
    mpfr_clear(mr);
}

static void test_set_scaled(long sv, unsigned long uv, long exp)
{
    pbf_t p;
    mpfr_t m;

    pbf_init2(p, 128);
    mpfr_init2(m, 128);

    for (size_t k = 0; k < sizeof(pbf_modes) / sizeof(pbf_modes[0]); k++) {
        int pr = pbf_set_si_2exp(p, sv, exp, pbf_modes[k]);
        int mr = mpfr_set_si_2exp(m, sv, exp, mpfr_modes[k]);
        record("set_si_2exp", pr, mr, p, m);

        pr = pbf_set_ui_2exp(p, uv, exp, pbf_modes[k]);
        mr = mpfr_set_ui_2exp(m, uv, exp, mpfr_modes[k]);
        record("set_ui_2exp", pr, mr, p, m);
    }

    pbf_clear(p);
    mpfr_clear(m);
}

static void test_special_values(void)
{
    pbf_t p, r;
    mpfr_t m, mr;

    pbf_init2(p, 128);
    pbf_init2(r, 128);
    mpfr_init2(m, 128);
    mpfr_init2(mr, 128);

    for (int kind = 0; kind < 4; kind++) {
        if (kind == 0) {
            pbf_set_nan(p);
            mpfr_set_nan(m);
        } else if (kind == 1) {
            pbf_set_inf(p, 1);
            mpfr_set_inf(m, 1);
        } else if (kind == 2) {
            pbf_set_inf(p, -1);
            mpfr_set_inf(m, -1);
        } else if (kind == 3) {
            pbf_set_zero(p, -1);
            mpfr_set_zero(m, -1);
        }

        for (size_t k = 0; k < sizeof(pbf_modes) / sizeof(pbf_modes[0]); k++) {
            int pr = pbf_mul_2si(r, p, -17, pbf_modes[k]);
            int mrtn = mpfr_mul_2si(mr, m, -17, mpfr_modes[k]);
            record("special_mul_2si", pr, mrtn, r, mr);

            pr = pbf_mul_2ui(r, p, 17, pbf_modes[k]);
            mrtn = mpfr_mul_2ui(mr, m, 17, mpfr_modes[k]);
            record("special_mul_2ui", pr, mrtn, r, mr);

            pr = pbf_div_2ui(r, p, 17, pbf_modes[k]);
            mrtn = mpfr_div_2ui(mr, m, 17, mpfr_modes[k]);
            record("special_div_2ui", pr, mrtn, r, mr);
        }
    }

    pbf_clear(p);
    pbf_clear(r);
    mpfr_clear(m);
    mpfr_clear(mr);
}

int main(void)
{
    static const char *inputs[] = {
        "0", "-0", "1", "-1", "1.5", "-1.5",
        "0.1", "-0.1", "3.141592653589793238462643383279502884",
        "1e-300", "-1e-300", "1e300", "-1e300"
    };

    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        test_scaling_value(inputs[i], 17, 17, 0);
        test_scaling_value(inputs[i], -17, 17, 0);
        test_scaling_value(inputs[i], 17, 17, 1);
        test_scaling_value(inputs[i], -17, 17, 1);
    }

    test_set_scaled(0, 0, 0);
    test_set_scaled(1, 1, 0);
    test_set_scaled(-1, 1, 0);
    test_set_scaled(LONG_MIN, ULONG_MAX, 0);
    test_set_scaled(LONG_MAX, ULONG_MAX, 0);
    test_set_scaled(-1234567, 1234567, 1000);
    test_set_scaled(-1234567, 1234567, -1000);

    /* Exponent-boundary and extreme-shift probes. */
    test_scaling_value("1", LONG_MIN, ULONG_MAX, 0);
    test_scaling_value("-1", LONG_MAX, ULONG_MAX, 0);
    test_scaling_value("1", LONG_MIN, ULONG_MAX, 1);
    test_scaling_value("-1", LONG_MAX, ULONG_MAX, 1);

    test_special_values();

    printf("\nScaling differential checks: %u\n", checks);
    printf("Failures: %u\n", failures);

    return failures ? 1 : 0;
}

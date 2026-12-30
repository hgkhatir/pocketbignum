#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <math.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define PREC 256

static unsigned checks, failures;

#define CHECK(c, msg) do { \
    checks++; \
    if (!(c)) { \
        failures++; \
        printf("FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *s = pbf_get_str(NULL, &e, 2,
                          (size_t)pbf_get_prec(src), src, PBF_RNDN);
    size_t n, digits;
    long shift;
    int rc;

    if (!s) return -1;

    rc = mpfr_set_str(dst, s, 2, MPFR_RNDN);
    if (rc == 0) {
        n = strlen(s);
        digits = n;
        if (s[0] == '-' || s[0] == '+') digits--;
        shift = (long)e - (long)digits;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(s);
    return rc;
}

static int check_result(
    const char *name, int rc, int mrc,
    pbf_srcptr result, mpfr_srcptr expected,
    mpfr_ptr actual)
{
    int ok = 1;

    CHECK(rc != -2, "wrapper unexpectedly returned allocation failure");
    if (rc == -2) return 0;

    CHECK(pbf_to_mpfr(actual, result) == 0,
          "convert wrapper result to MPFR");

    if (!(
            (mpfr_nan_p(actual) && mpfr_nan_p(expected)) ||
            (mpfr_inf_p(actual) && mpfr_inf_p(expected) &&
             mpfr_signbit(actual) == mpfr_signbit(expected)) ||
            (mpfr_zero_p(actual) && mpfr_zero_p(expected) &&
             mpfr_signbit(actual) == mpfr_signbit(expected)) ||
            mpfr_equal_p(actual, expected)
        )) {
        printf("FAIL: %s numerical result differs from MPFR\n", name);
        failures++;
        ok = 0;
    } else {
        checks++;
    }

    if (rc != mrc) {
        printf("FAIL: %s ternary result %d, MPFR %d\n", name, rc, mrc);
        failures++;
        ok = 0;
    } else {
        checks++;
    }

    return ok;
}

enum wrapper_op {
    W_ADD_Z, W_SUB_Z, W_ADD_D, W_SUB_D,
    W_ADD_UI, W_ADD_SI, W_SUB_UI, W_SUB_SI,
    W_UI_SUB, W_SI_SUB
};

static int run_wrapper(
    enum wrapper_op op, pbf_ptr r, pbf_srcptr a, pbf_srcptr b,
    pbz_srcptr z, unsigned long u, long si, double d, pbf_rnd_t rnd)
{
    switch (op) {
    case W_ADD_Z:  return pbf_add_z(r, a, z, rnd);
    case W_SUB_Z:  return pbf_sub_z(r, a, z, rnd);
    case W_ADD_D:  return pbf_add_d(r, a, d, rnd);
    case W_SUB_D:  return pbf_sub_d(r, a, d, rnd);
    case W_ADD_UI: return pbf_add_ui(r, a, u, rnd);
    case W_ADD_SI: return pbf_add_si(r, a, si, rnd);
    case W_SUB_UI: return pbf_sub_ui(r, a, u, rnd);
    case W_SUB_SI: return pbf_sub_si(r, a, si, rnd);
    case W_UI_SUB: return pbf_ui_sub(r, u, b, rnd);
    case W_SI_SUB: return pbf_si_sub(r, si, b, rnd);
    }
    return -99;
}

static int run_mpfr(
    enum wrapper_op op, mpfr_ptr r, mpfr_srcptr a, mpfr_srcptr b,
    mpz_srcptr z, unsigned long u, long si, double d, mpfr_rnd_t rnd)
{
    switch (op) {
    case W_ADD_Z:  return mpfr_add_z(r, a, z, rnd);
    case W_SUB_Z:  return mpfr_sub_z(r, a, z, rnd);
    case W_ADD_D:  return mpfr_add_d(r, a, d, rnd);
    case W_SUB_D:  return mpfr_sub_d(r, a, d, rnd);
    case W_ADD_UI: return mpfr_add_ui(r, a, u, rnd);
    case W_ADD_SI: return mpfr_add_si(r, a, si, rnd);
    case W_SUB_UI: return mpfr_sub_ui(r, a, u, rnd);
    case W_SUB_SI: return mpfr_sub_si(r, a, si, rnd);
    case W_UI_SUB: return mpfr_ui_sub(r, u, b, rnd);
    case W_SI_SUB: return mpfr_si_sub(r, si, b, rnd);
    }
    return -99;
}

static void test_case(
    const char *name, enum wrapper_op op,
    pbf_srcptr a, pbf_srcptr b, mpfr_srcptr ma, mpfr_srcptr mb,
    pbz_srcptr z, mpz_srcptr mz, unsigned long u, long si, double d,
    pbf_rnd_t prnd, mpfr_rnd_t mrnd)
{
    pbf_t result;
    mpfr_t expected, actual;
    int rc, mrc;

    pbf_init2(result, PREC);
    mpfr_inits2(PREC, expected, actual, (mpfr_ptr)0);

    mrc = run_mpfr(op, expected, ma, mb, mz, u, si, d, mrnd);
    rc = run_wrapper(op, result, a, b, z, u, si, d, prnd);

    if (check_result(name, rc, mrc, result, expected, actual))
        printf("PASS: %s\n", name);

    mpfr_clears(actual, expected, (mpfr_ptr)0);
    pbf_clear(result);
}

int main(void)
{
    pbf_t a, b;
    pbz_t z;
    mpfr_t ma, mb;
    mpz_t mz;
    static const pbf_rnd_t pr[] = {
        PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA
    };
    static const mpfr_rnd_t mr[] = {
        MPFR_RNDN, MPFR_RNDZ, MPFR_RNDU, MPFR_RNDD, MPFR_RNDA
    };
    static const enum wrapper_op ops[] = {
        W_ADD_Z, W_SUB_Z, W_ADD_D, W_SUB_D,
        W_ADD_UI, W_ADD_SI, W_SUB_UI, W_SUB_SI,
        W_UI_SUB, W_SI_SUB
    };
    static const char *names[] = {
        "add_z", "sub_z", "add_d", "sub_d",
        "add_ui", "add_si", "sub_ui", "sub_si",
        "ui_sub", "si_sub"
    };

    pbf_init2(a, PREC);
    pbf_init2(b, PREC);
    pbz_init(z);
    mpfr_inits2(PREC, ma, mb, (mpfr_ptr)0);
    mpz_init(mz);

    mpfr_set_str(ma, "1.234567890123456789", 10, MPFR_RNDN);
    mpfr_set_str(mb, "-9.876543210987654321", 10, MPFR_RNDN);
    CHECK(pbf_set_str(a, "1.234567890123456789", 10, PBF_RNDN) == 0,
          "set PBF a");
    CHECK(pbf_set_str(b, "-9.876543210987654321", 10, PBF_RNDN) == 0,
          "set PBF b");

    mpz_set_si(mz, -1234567);
    pbz_set_si(z, -1234567);

    for (size_t k = 0; k < sizeof(pr)/sizeof(pr[0]); ++k) {
        for (size_t i = 0; i < sizeof(ops)/sizeof(ops[0]); ++i) {
            test_case(names[i], ops[i], a, b, ma, mb, z, mz,
                      ULONG_MAX, LONG_MIN, -0.125, pr[k], mr[k]);
        }
    }

    /* Zero shortcuts, including signed zero for the double wrappers. */
    mpz_set_ui(mz, 0);
    pbz_set_ui(z, 0);
    for (size_t k = 0; k < sizeof(pr)/sizeof(pr[0]); ++k) {
        test_case("add_z zero", W_ADD_Z, a, b, ma, mb, z, mz,
                  0, 0, 0.0, pr[k], mr[k]);
        test_case("sub_z zero", W_SUB_Z, a, b, ma, mb, z, mz,
                  0, 0, -0.0, pr[k], mr[k]);
        test_case("add_ui zero", W_ADD_UI, a, b, ma, mb, z, mz,
                  0, 0, 0.0, pr[k], mr[k]);
        test_case("sub_si zero", W_SUB_SI, a, b, ma, mb, z, mz,
                  0, 0, 0.0, pr[k], mr[k]);
    }

    /* Special double values. */
    {
        const double ds[] = { 0.0, -0.0, INFINITY, -INFINITY, NAN };
        for (size_t i = 0; i < sizeof(ds)/sizeof(ds[0]); ++i) {
            for (size_t k = 0; k < sizeof(pr)/sizeof(pr[0]); ++k) {
                test_case("add_d special", W_ADD_D, a, b, ma, mb, z, mz,
                          0, 0, ds[i], pr[k], mr[k]);
                test_case("sub_d special", W_SUB_D, a, b, ma, mb, z, mz,
                          0, 0, ds[i], pr[k], mr[k]);
            }
        }
    }

    /* Explicit integer boundary values. */
    {
        const unsigned long us[] = { 0UL, 1UL, ULONG_MAX };
        const long sis[] = { 0L, LONG_MAX, LONG_MIN };
        for (size_t i = 0; i < 3; ++i) {
            for (size_t k = 0; k < sizeof(pr)/sizeof(pr[0]); ++k) {
                test_case("add_ui boundary", W_ADD_UI, a, b, ma, mb, z, mz,
                          us[i], 0, 0.0, pr[k], mr[k]);
                test_case("sub_ui boundary", W_SUB_UI, a, b, ma, mb, z, mz,
                          us[i], 0, 0.0, pr[k], mr[k]);
                test_case("add_si boundary", W_ADD_SI, a, b, ma, mb, z, mz,
                          0, sis[i], 0.0, pr[k], mr[k]);
                test_case("sub_si boundary", W_SUB_SI, a, b, ma, mb, z, mz,
                          0, sis[i], 0.0, pr[k], mr[k]);
                test_case("ui_sub boundary", W_UI_SUB, a, b, ma, mb, z, mz,
                          us[i], 0, 0.0, pr[k], mr[k]);
                test_case("si_sub boundary", W_SI_SUB, a, b, ma, mb, z, mz,
                          0, sis[i], 0.0, pr[k], mr[k]);
            }
        }
    }

    mpz_clear(mz);
    mpfr_clears(mb, ma, (mpfr_ptr)0);
    pbz_clear(z);
    pbf_clear(b);
    pbf_clear(a);

    printf("\nChecks: %u\nFailures: %u\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

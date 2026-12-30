#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define TEST_PREC 13000
#define RESULT_PREC 512

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t alloc_calls, successful_allocs, free_calls, fail_at;
static unsigned checks, failures;

#define CHECK(c, msg) do { \
    checks++; \
    if (!(c)) { \
        failures++; \
        printf("FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

/* hassan: Exact MPFR -> PBF conversion through binary significand syntax. */
static int mpfr_to_pbf_exact(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);
    char *text;
    size_t len, ndigits;
    long shift;
    int ret;

    if (!digits)
        return -1;

    len = strlen(digits);
    ndigits = len;
    if (digits[0] == '-' || digits[0] == '+')
        ndigits--;

    text = malloc(len + 48);
    if (!text) {
        mpfr_free_str(digits);
        return -1;
    }

    shift = (long)e - (long)ndigits;
    snprintf(text, len + 48, "%sp%ld", digits, shift);
    ret = pbf_set_str(dst, text, 2, PBF_RNDN);

    free(text);
    mpfr_free_str(digits);
    return ret;
}

/* hassan: Exact PBF -> MPFR conversion through binary significand syntax. */
static int pbf_to_mpfr_exact(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *digits = pbf_get_str(
        NULL, &e, 2, (size_t)pbf_get_prec(src), src, PBF_RNDN
    );
    size_t len, ndigits;
    long shift;
    int ret;

    if (!digits)
        return -1;

    ret = mpfr_set_str(dst, digits, 2, MPFR_RNDN);
    if (ret == 0) {
        len = strlen(digits);
        ndigits = len;
        if (digits[0] == '-' || digits[0] == '+')
            ndigits--;

        shift = (long)e - (long)ndigits;
        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(digits);
    return ret;
}

static void *test_alloc(size_t n)
{
    void *p;

    alloc_calls++;
    if (fail_at && alloc_calls == fail_at)
        return NULL;

    p = malloc(n);
    if (p)
        successful_allocs++;

    return p;
}

static void *test_realloc(void *p, size_t old_size, size_t new_size)
{
    (void)old_size;
    return realloc(p, new_size);
}

static void test_free(void *p, size_t n)
{
    (void)n;
    if (p) {
        free_calls++;
        free(p);
    }
}

static void install_allocator(size_t failure_point)
{
    alloc_calls = 0;
    successful_allocs = 0;
    free_calls = 0;
    fail_at = failure_point;

    pbn_set_memory_functions(test_alloc, test_realloc, test_free);
}

static void restore_allocator(void)
{
    pbn_set_memory_functions(old_alloc, old_realloc, old_free);
}

enum wrapper_op {
    W_ADD_Z, W_SUB_Z, W_ADD_D, W_SUB_D,
    W_ADD_UI, W_ADD_SI, W_SUB_UI, W_SUB_SI,
    W_UI_SUB, W_SI_SUB
};

static int run_wrapper(
    enum wrapper_op op, pbf_ptr r, pbf_srcptr a, pbf_srcptr b,
    pbz_srcptr z, unsigned long u, long si, double d
) {
    switch (op) {
    case W_ADD_Z:  return pbf_add_z(r, a, z, PBF_RNDN);
    case W_SUB_Z:  return pbf_sub_z(r, a, z, PBF_RNDN);
    case W_ADD_D:  return pbf_add_d(r, a, d, PBF_RNDN);
    case W_SUB_D:  return pbf_sub_d(r, a, d, PBF_RNDN);
    case W_ADD_UI: return pbf_add_ui(r, a, u, PBF_RNDN);
    case W_ADD_SI: return pbf_add_si(r, a, si, PBF_RNDN);
    case W_SUB_UI: return pbf_sub_ui(r, a, u, PBF_RNDN);
    case W_SUB_SI: return pbf_sub_si(r, a, si, PBF_RNDN);
    case W_UI_SUB: return pbf_ui_sub(r, u, b, PBF_RNDN);
    case W_SI_SUB: return pbf_si_sub(r, si, b, PBF_RNDN);
    }
    return -99;
}

static int run_mpfr(
    enum wrapper_op op, mpfr_ptr r, mpfr_srcptr a, mpfr_srcptr b,
    mpz_srcptr z, unsigned long u, long si, double d
) {
    switch (op) {
    case W_ADD_Z:  return mpfr_add_z(r, a, z, MPFR_RNDN);
    case W_SUB_Z:  return mpfr_sub_z(r, a, z, MPFR_RNDN);
    case W_ADD_D:  return mpfr_add_d(r, a, d, MPFR_RNDN);
    case W_SUB_D:  return mpfr_sub_d(r, a, d, MPFR_RNDN);
    case W_ADD_UI: return mpfr_add_ui(r, a, u, MPFR_RNDN);
    case W_ADD_SI: return mpfr_add_si(r, a, si, MPFR_RNDN);
    case W_SUB_UI: return mpfr_sub_ui(r, a, u, MPFR_RNDN);
    case W_SUB_SI: return mpfr_sub_si(r, a, si, MPFR_RNDN);
    case W_UI_SUB: return mpfr_ui_sub(r, u, b, MPFR_RNDN);
    case W_SI_SUB: return mpfr_si_sub(r, si, b, MPFR_RNDN);
    }
    return -99;
}

/* hassan: Verify every recoverable allocation failure for one wrapper. */
static void check_wrapper(
    const char *name, enum wrapper_op op,
    pbf_srcptr a, pbf_srcptr b, mpfr_srcptr ma, mpfr_srcptr mb,
    pbz_srcptr z, mpz_srcptr mz,
    unsigned long u, long si, double d
) {
    pbf_t result;
    mpfr_t expected, actual;
    size_t baseline;
    int rc, mrc;

    pbf_init2(result, RESULT_PREC);
    mpfr_inits2(RESULT_PREC, expected, actual, (mpfr_ptr)0);

    mrc = run_mpfr(op, expected, ma, mb, mz, u, si, d);

    pbf_set_ui(result, 7, PBF_RNDN);

    install_allocator(0);
    rc = run_wrapper(op, result, a, b, z, u, si, d);
    baseline = alloc_calls;
    restore_allocator();

    CHECK(rc != -2, "baseline operation succeeds");
    CHECK(baseline > 0, "wrapper exercises heap workspace");
    CHECK(successful_allocs == baseline,
          "baseline allocation accounting");
    CHECK(free_calls == successful_allocs,
          "baseline releases all temporary allocations");

    if (rc != -2 && pbf_to_mpfr_exact(actual, result) == 0) {
        CHECK(mpfr_equal_p(actual, expected),
              "successful result matches MPFR");
        CHECK(rc == mrc, "successful ternary result matches MPFR");
    } else {
        CHECK(0, "convert successful result to MPFR");
    }

    printf("%s: baseline allocations=%zu\n", name, baseline);

    for (size_t i = 1; i <= baseline; ++i) {
        size_t calls, successful, frees;

        pbf_set_ui(result, 7, PBF_RNDN);

        install_allocator(i);
        rc = run_wrapper(op, result, a, b, z, u, si, d);

        calls = alloc_calls;
        successful = successful_allocs;
        frees = free_calls;
        restore_allocator();

        CHECK(rc == -2, "injected failure returns -2");
        CHECK(calls == i, "failure allocation call count");
        CHECK(successful == i - 1,
              "failure successful allocation count");
        CHECK(frees == successful,
              "failure releases all prior allocations");
        CHECK(pbf_cmp_ui(result, 7) == 0,
              "failure leaves destination unchanged");

        if (rc == -2 && calls == i &&
            successful == i - 1 && frees == successful &&
            pbf_cmp_ui(result, 7) == 0)
            printf("PASS: %s failure point %zu\n", name, i);
    }

    mpfr_clears(actual, expected, (mpfr_ptr)0);
    pbf_clear(result);
}

int main(void)
{
    pbf_t a, b;
    pbz_t z;
    mpfr_t ma, mb, tmp;
    mpz_t mz;

    static const enum wrapper_op ops[] = {
        W_ADD_Z, W_SUB_Z, W_ADD_D, W_SUB_D,
        W_ADD_UI, W_ADD_SI, W_SUB_UI, W_SUB_SI,
        W_UI_SUB, W_SI_SUB, W_SI_SUB
    };

    static const char *names[] = {
        "add_z", "sub_z", "add_d", "sub_d",
        "add_ui", "add_si", "sub_ui", "sub_si",
        "ui_sub", "si_sub positive", "si_sub negative"
    };

    static const long si_values[] = {
        -1, -1, -1, -1, -1, -1, -1, -1, 0, 1, -1
    };

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    pbf_init2(a, TEST_PREC);
    pbf_init2(b, TEST_PREC);
    pbz_init(z);

    mpfr_inits2(TEST_PREC, ma, mb, tmp, (mpfr_ptr)0);
    mpz_init(mz);

    /* Large mantissas force the addition-family heap workspace. */
    mpfr_set_ui(ma, 1, MPFR_RNDN);
    mpfr_set_ui_2exp(tmp, 1, -12500, MPFR_RNDN);
    mpfr_add(ma, ma, tmp, MPFR_RNDN);

    mpfr_set(ma, ma, MPFR_RNDN);
    mpfr_set(mb, ma, MPFR_RNDN);

    CHECK(mpfr_to_pbf_exact(a, ma) == 0, "convert operand a");
    CHECK(mpfr_to_pbf_exact(b, mb) == 0, "convert operand b");

    pbz_set_ui(z, 1);
    mpz_set_ui(mz, 1);

    for (size_t i = 0; i < sizeof(ops) / sizeof(ops[0]); ++i) {
        check_wrapper(
            names[i], ops[i], a, b, ma, mb, z, mz,
            1UL, si_values[i], -0.125
        );
    }

    restore_allocator();

    mpz_clear(mz);
    mpfr_clears(tmp, mb, ma, (mpfr_ptr)0);
    pbz_clear(z);
    pbf_clear(b);
    pbf_clear(a);

    printf("\nChecks: %u\nFailures: %u\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#include <mpfr.h>



#define INPUT_PREC 256
#define RESULT_PREC 53
#define FAILURE_RESULT_PREC 13000

static unsigned checks;
static unsigned failures;

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t alloc_calls;
static size_t successful_allocs;
static size_t free_calls;
static size_t fail_at;

#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { \
        failures++; \
        printf("FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

/* hassan: Compare finite PBF and MPFR values exactly through binary strings. */
static int compare(pbf_srcptr p, mpfr_srcptr m)
{
    if (mpfr_nan_p(m))
        return pbf_nan_p(p);

    if (mpfr_inf_p(m)) {
        if (!pbf_inf_p(p))
            return 0;
        return (mpfr_sgn(m) < 0) == (pbf_sgn(p) < 0);
    }

    if (mpfr_zero_p(m))
        return pbf_zero_p(p);

    if (pbf_nan_p(p) || pbf_inf_p(p) || pbf_zero_p(p))
        return 0;

    long pe;
    mpfr_exp_t me;

    char *ps = pbf_get_str(NULL, &pe, 2, 0, p, PBF_RNDN);
    char *ms = mpfr_get_str(NULL, &me, 2, 0, m, MPFR_RNDN);

    int ok = ps && ms && pe == (long)me && strcmp(ps, ms) == 0;

    if (ps)
        pbf_free_str(ps);
    if (ms)
        mpfr_free_str(ms);

    return ok;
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

static const pbf_rnd_t pbf_modes[] = {
    PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA
};

static const mpfr_rnd_t mpfr_modes[] = {
    MPFR_RNDN, MPFR_RNDZ, MPFR_RNDU, MPFR_RNDD, MPFR_RNDA
};

/* hassan: Differential test for both denominator paths and signed operands. */

/* hassan: Differential test for both denominator paths and signed operands. */
static void check_division(
    const char *a_text,
    const char *b_text,
    int alias,
    const char *description
)
{
    pbf_t a, b, result, saved, alias_value;
    mpfr_t ma, mb, expected, actual;
    int setup_ok = 1;

    pbf_init2(a, INPUT_PREC);
    pbf_init2(b, INPUT_PREC);
    pbf_init2(result, RESULT_PREC);
    pbf_init2(saved, INPUT_PREC);
    pbf_init2(alias_value, RESULT_PREC);

    mpfr_inits2(INPUT_PREC, ma, mb, (mpfr_ptr)0);
    mpfr_inits2(RESULT_PREC, expected, actual, (mpfr_ptr)0);

    if (pbf_set_str(a, a_text, 10, PBF_RNDN) != 0 ||
        pbf_set_str(b, b_text, 10, PBF_RNDN) != 0 ||
        mpfr_set_str(ma, a_text, 10, MPFR_RNDN) != 0 ||
        mpfr_set_str(mb, b_text, 10, MPFR_RNDN) != 0) {
        printf("Input construction failed: %s / %s\n", a_text, b_text);
        failures++;
        setup_ok = 0;
    }

    if (setup_ok) {
        CHECK(pbf_set(saved, a, PBF_RNDN) == 0,
              "save original numerator");

        CHECK(compare(a, ma), "PBF numerator matches MPFR input");
        CHECK(compare(b, mb), "PBF denominator matches MPFR input");

        if (pbf_zero_p(b)) {
            CHECK(0, "test denominator must be nonzero");
            setup_ok = 0;
        }
    }

    if (setup_ok) {
        for (unsigned i = 0;
             i < sizeof(pbf_modes) / sizeof(pbf_modes[0]); ++i) {

            pbf_ptr destination = alias ? alias_value : result;
            pbf_view numerator;
            mpfr_srcptr reference_numerator;

            if (alias) {
                /* Restore the same 53-bit operand before each operation. */
                int set_rc = pbf_set(alias_value, saved, PBF_RNDN);

                CHECK(set_rc != -2, "restore alias numerator");

                mpfr_set(actual, ma, MPFR_RNDN);

                CHECK(compare(alias_value, actual),
                      "alias numerator matches MPFR precision");

                numerator = pbf_view_of(alias_value);
                reference_numerator = actual;
            } else {
                numerator = pbf_view_of(a);
                reference_numerator = ma;
            }

            int prc = pbf_exp2_div_try(
                destination,
                numerator,
                pbf_view_of(b),
                pbf_modes[i],
                1
            );

            int mrc = mpfr_div(
                expected,
                reference_numerator,
                mb,
                mpfr_modes[i]
            );

            CHECK(compare(destination, expected),
                  "quotient matches MPFR");

            CHECK((prc > 0) == (mrc > 0) &&
                  (prc < 0) == (mrc < 0),
                  "ternary rounding direction matches MPFR");

            if (!compare(destination, expected) ||
                ((prc > 0) != (mrc > 0)) ||
                ((prc < 0) != (mrc < 0))) {
                printf("Mismatch: %s, a=%s b=%s alias=%d mode=%u "
                       "PBF rc=%d MPFR rc=%d\n",
                       description, a_text, b_text, alias, i, prc, mrc);
            }
        }
    }

    pbf_clear(a);
    pbf_clear(b);
    pbf_clear(result);
    pbf_clear(saved);
    pbf_clear(alias_value);

    mpfr_clears(ma, mb, expected, actual, (mpfr_ptr)0);
}


static void test_invalid_arguments(void)
{
    pbf_t a, b, r;

    pbf_init2(a, 128);
    pbf_init2(b, 128);
    pbf_init2(r, 128);

    pbf_set_ui(a, 5, PBF_RNDN);
    pbf_set_ui(b, 3, PBF_RNDN);
    pbf_set_ui(r, 17, PBF_RNDN);

    CHECK(
        pbf_exp2_div_try(
            r, pbf_view_of(a), pbf_view_of(b),
            (pbf_rnd_t)99, 1
        ) == -2,
        "invalid rounding mode rejected"
    );
    CHECK(pbf_cmp_ui(r, 17) == 0,
          "invalid rounding mode preserves destination");

    CHECK(
        pbf_exp2_div_try(
            r, pbf_view_of(a), pbf_view_of(b),
            PBF_RNDN, 2
        ) == -2,
        "invalid chk value rejected"
    );
    CHECK(pbf_cmp_ui(r, 17) == 0,
          "invalid chk preserves destination");

    pbf_clear(a);
    pbf_clear(b);
    pbf_clear(r);
}

/* hassan: Inject every heap-workspace allocation failure in the wrapper. */
static void test_allocation_failures(void)
{
    pbf_t a, b, result;
    size_t baseline;
    int rc;

    pbf_init2(a, INPUT_PREC);
    pbf_init2(b, INPUT_PREC);
    pbf_init2(result, FAILURE_RESULT_PREC);

    CHECK(
        pbf_set_str(
            a,
            "123456789012345678901234567890123456789",
            10, PBF_RNDN
        ) >= 0,
        "construct allocation-test numerator"
    );

    CHECK(pbf_set_ui(b, 7, PBF_RNDN) >= 0,
          "construct one-limb allocation-test denominator");

    pbf_set_ui(result, 17, PBF_RNDN);

    install_allocator(0);
    rc = pbf_exp2_div_try(
        result, pbf_view_of(a), pbf_view_of(b), PBF_RNDN, 1
    );

    baseline = alloc_calls;
    restore_allocator();

    CHECK(rc != -2, "allocation-test baseline succeeds");
    CHECK(baseline > 0, "large result precision uses heap workspace");
    CHECK(successful_allocs == baseline,
          "baseline allocation accounting");
    CHECK(free_calls == successful_allocs,
          "baseline frees all temporary allocations");

    if (rc == -2 || baseline == 0 ||
        successful_allocs != baseline ||
        free_calls != successful_allocs) {
        printf("Cannot continue allocation-failure sweep.\n");
        goto cleanup;
    }

    printf("Allocation baseline: %zu\n", baseline);

    for (size_t i = 1; i <= baseline; ++i) {
        size_t calls, successful, frees;

        pbf_set_ui(result, 17, PBF_RNDN);

        install_allocator(i);
        rc = pbf_exp2_div_try(
            result, pbf_view_of(a), pbf_view_of(b), PBF_RNDN, 1
        );

        calls = alloc_calls;
        successful = successful_allocs;
        frees = free_calls;
        restore_allocator();

        CHECK(rc == -2, "injected allocation failure returns -2");
        CHECK(calls == i, "injected failure point reached");
        CHECK(successful == i - 1,
              "only earlier allocations succeed");
        CHECK(frees == successful,
              "all successful temporary allocations are freed");
        CHECK(pbf_cmp_ui(result, 17) == 0,
              "destination unchanged after allocation failure");

        if (rc == -2 && calls == i &&
            successful == i - 1 && frees == successful &&
            pbf_cmp_ui(result, 17) == 0)
            printf("PASS: allocation failure point %zu\n", i);
    }

cleanup:
    restore_allocator();
    pbf_clear(a);
    pbf_clear(b);
    pbf_clear(result);
}

int main(void)
{
    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    /* One-limb denominator path: fits in both 32-bit and 64-bit limbs. */
    check_division("12375e-2", "7", 0, "one-limb positive denominator");
    check_division("-12375e-2", "7", 0, "one-limb negative numerator");
    check_division("12375e-2", "-7", 0, "one-limb negative denominator");
    check_division("-12375e-2", "-7", 0, "both operands negative");
    check_division("1", "3", 0, "inexact quotient");
    check_division("125e-3", "8", 0, "exact quotient");

    /* Multi-limb denominator path. */
    check_division(
        "123456789012345678901234567890125e-3",
        "9876543210987654321",
        0,
        "multi-limb positive denominator"
    );
    check_division(
        "-123456789012345678901234567890125e-3",
        "9876543210987654321",
        0,
        "multi-limb negative numerator"
    );
    check_division(
        "123456789012345678901234567890125e-3",
        "-9876543210987654321",
        0,
        "multi-limb negative denominator"
    );

    /* Aliasing: destination is also the numerator. */
    check_division("12375e-2", "7", 1, "one-limb alias");
    check_division(
        "123456789012345678901234567890125e-3",
        "9876543210987654321",
        1,
        "multi-limb alias"
    );

    test_invalid_arguments();
    test_allocation_failures();

    restore_allocator();

    printf(
        "\nchecks=%u failures=%u limb_bits=%d\n",
        checks, failures, PBN_B
    );

    return failures ? 1 : 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define TEST_PREC 13000
#define RESULT_PREC 512

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t alloc_calls;
static size_t successful_allocs;
static size_t free_calls;
static size_t fail_at;

static unsigned checks;
static unsigned failures;

#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { \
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

enum operation {
    OP_ADD,
    OP_SUB
};

/*
 * hassan: Test one public operation against MPFR, then fail every allocation
 * independently and verify the -2 contract and destination preservation.
 */
static void check_binary_operation(
    const char *name,
    pbf_srcptr a,
    pbf_srcptr b,
    mpfr_srcptr ma,
    mpfr_srcptr mb,
    enum operation op,
    pbf_rnd_t prnd,
    mpfr_rnd_t mrnd
)
{
    pbf_t result;
    mpfr_t expected, actual;
    size_t baseline;
    int rc, mrc;
    unsigned local_failures = 0;

    pbf_init2(result, RESULT_PREC);
    mpfr_inits2(RESULT_PREC, expected, actual, (mpfr_ptr)0);

    if (op == OP_ADD)
        mrc = mpfr_add(expected, ma, mb, mrnd);
    else
        mrc = mpfr_sub(expected, ma, mb, mrnd);

    pbf_set_ui(result, 7, PBF_RNDN);

    install_allocator(0);
    if (op == OP_ADD)
        rc = pbf_add(result, a, b, prnd);
    else
        rc = pbf_sub(result, a, b, prnd);

    baseline = alloc_calls;
    restore_allocator();

    CHECK(rc != -2, "successful operation must not return -2");
    CHECK(baseline > 0, "test must exercise a heap workspace");
    CHECK(successful_allocs == baseline,
          "baseline allocation accounting");
    CHECK(free_calls == successful_allocs,
          "baseline temporary allocations released");

    if (rc != -2 && pbf_to_mpfr_exact(actual, result) == 0) {
        CHECK(mpfr_equal_p(actual, expected),
              "PBF result equals MPFR result");
        CHECK(rc == mrc, "PBF ternary result equals MPFR ternary result");
    } else {
        CHECK(0, "convert successful PBF result to MPFR");
    }

    printf("%s: baseline allocations=%zu\n", name, baseline);

    for (size_t i = 1; i <= baseline; ++i) {
        size_t calls, successful, frees;

        pbf_set_ui(result, 7, PBF_RNDN);
        install_allocator(i);

        if (op == OP_ADD)
            rc = pbf_add(result, a, b, prnd);
        else
            rc = pbf_sub(result, a, b, prnd);

        calls = alloc_calls;
        successful = successful_allocs;
        frees = free_calls;
        restore_allocator();

        if (rc != -2) {
            printf("FAIL: %s failure point %zu returned %d, expected -2\n",
                   name, i, rc);
            local_failures++;
        }
        if (calls != i || successful != i - 1 || frees != successful) {
            printf("FAIL: %s allocation accounting at point %zu "
                   "(calls=%zu successful=%zu frees=%zu)\n",
                   name, i, calls, successful, frees);
            local_failures++;
        }
        if (pbf_cmp_ui(result, 7) != 0) {
            printf("FAIL: %s modified destination at failure point %zu\n",
                   name, i);
            local_failures++;
        }

        if (rc == -2 && calls == i &&
            successful == i - 1 && frees == successful &&
            pbf_cmp_ui(result, 7) == 0) {
            printf("PASS: %s allocation failure point %zu\n", name, i);
        }
    }

    checks++;
    if (local_failures) {
        failures += local_failures;
        printf("FAIL: %s (%u failure checks)\n", name, local_failures);
    }

    restore_allocator();
    mpfr_clears(actual, expected, (mpfr_ptr)0);
    pbf_clear(result);
}

/*
 * hassan: Exercise pbf_round_try() through public pbf_add(r, r, zero).
 * The input precision forces the overlapping mantissa copy onto the heap.
 */
static void check_alias_zero(void)
{
    pbf_t x, original, zero;
    mpfr_t expected, actual;
    size_t baseline;
    int rc;

    pbf_init2(x, TEST_PREC);
    pbf_init2(original, TEST_PREC);
    pbf_init2(zero, TEST_PREC);
    mpfr_inits2(TEST_PREC, expected, actual, (mpfr_ptr)0);

    mpfr_set_ui(expected, 1, MPFR_RNDN);
    mpfr_set_ui_2exp(actual, 1, -12500, MPFR_RNDN);
    mpfr_add(expected, expected, actual, MPFR_RNDN);

    CHECK(mpfr_to_pbf_exact(x, expected) == 0,
          "construct large alias input");
    pbf_set(original, x, PBF_RNDN);
    pbf_set_zero(zero, 1);

    install_allocator(0);
    rc = pbf_add(x, x, zero, PBF_RNDN);
    baseline = alloc_calls;
    restore_allocator();

    CHECK(rc != -2, "alias-zero baseline succeeds");
    CHECK(baseline > 0, "alias-zero forces heap overlap copy");
    CHECK(successful_allocs == baseline,
          "alias-zero baseline allocation accounting");
    CHECK(free_calls == successful_allocs,
          "alias-zero baseline releases copy");

    if (pbf_to_mpfr_exact(actual, x) == 0)
        CHECK(mpfr_equal_p(actual, expected),
              "alias-zero preserves exact value");
    else
        CHECK(0, "convert alias-zero result");

    for (size_t i = 1; i <= baseline; ++i) {
        size_t calls, successful, frees;

        pbf_set(x, original, PBF_RNDN);
        install_allocator(i);
        rc = pbf_add(x, x, zero, PBF_RNDN);

        calls = alloc_calls;
        successful = successful_allocs;
        frees = free_calls;
        restore_allocator();

        CHECK(rc == -2, "alias-zero allocation failure returns -2");
        CHECK(calls == i, "alias-zero failure allocation call count");
        CHECK(successful == i - 1,
              "alias-zero failure successful allocation count");
        CHECK(frees == successful,
              "alias-zero failure releases prior allocations");
        CHECK(pbf_cmp(x, original) == 0,
              "alias-zero failure leaves destination unchanged");
    }

    restore_allocator();
    mpfr_clears(actual, expected, (mpfr_ptr)0);
    pbf_clear(zero);
    pbf_clear(original);
    pbf_clear(x);
}

int main(void)
{
    pbf_t a, b;
    mpfr_t ma, mb;
    static const pbf_rnd_t prnds[] = {
        PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA
    };
    static const mpfr_rnd_t mrnds[] = {
        MPFR_RNDN, MPFR_RNDZ, MPFR_RNDU, MPFR_RNDD, MPFR_RNDA
    };

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    pbf_init2(a, TEST_PREC);
    pbf_init2(b, TEST_PREC);
    mpfr_inits2(TEST_PREC, ma, mb, (mpfr_ptr)0);

    /* Aligned operands: both mantissas require a heap workspace. */
    mpfr_set_ui(ma, 1, MPFR_RNDN);
    mpfr_set_ui_2exp(mb, 1, -10000, MPFR_RNDN);
    mpfr_add(ma, ma, mb, MPFR_RNDN);
    mpfr_set_ui(mb, 1, MPFR_RNDN);
    mpfr_sub(mb, mb, ma, MPFR_RNDN);

    CHECK(mpfr_to_pbf_exact(a, ma) == 0, "convert aligned operand a");
    CHECK(mpfr_to_pbf_exact(b, mb) == 0, "convert aligned operand b");

    for (size_t i = 0; i < sizeof(prnds) / sizeof(prnds[0]); ++i) {
        check_binary_operation("aligned add", a, b, ma, mb,
                               OP_ADD, prnds[i], mrnds[i]);
        check_binary_operation("aligned sub", a, b, ma, mb,
                               OP_SUB, prnds[i], mrnds[i]);
    }

    /*
     * Sticky path: a is near one, while b is far below the rounding
     * position. The sticky workspace is larger than PBN_STACK_LIMBS.
     */
    mpfr_set_ui(ma, 1, MPFR_RNDN);
    mpfr_set_ui_2exp(mb, 1, -12500, MPFR_RNDN);
    mpfr_add(ma, ma, mb, MPFR_RNDN);
    mpfr_set_ui_2exp(mb, 1, -20000, MPFR_RNDN);

    CHECK(mpfr_to_pbf_exact(a, ma) == 0, "convert sticky operand a");
    CHECK(mpfr_to_pbf_exact(b, mb) == 0, "convert sticky operand b");

    for (size_t i = 0; i < sizeof(prnds) / sizeof(prnds[0]); ++i) {
        check_binary_operation("sticky add", a, b, ma, mb,
                               OP_ADD, prnds[i], mrnds[i]);
        check_binary_operation("sticky sub", a, b, ma, mb,
                               OP_SUB, prnds[i], mrnds[i]);
    }

    check_alias_zero();

    restore_allocator();
    mpfr_clears(mb, ma, (mpfr_ptr)0);
    pbf_clear(b);
    pbf_clear(a);

    printf("\nChecks: %u\nFailures: %u\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

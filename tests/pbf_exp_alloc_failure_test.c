#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t alloc_calls;
static size_t successful_allocs;
static size_t free_calls;
static size_t fail_at;
static int trace_allocations;

/* hassan: Convert an MPFR value to PBF through its binary significand. */
static int mpfr_to_pbf_exact(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);

    if (!digits)
        return -1;

    size_t len = strlen(digits);
    size_t ndigits = len;

    if (digits[0] == '-' || digits[0] == '+')
        ndigits--;

    char *text = malloc(len + 48);
    if (!text) {
        mpfr_free_str(digits);
        return -1;
    }

    long shift = (long)e - (long)ndigits;
    snprintf(text, len + 48, "%sp%ld", digits, shift);

    int ret = pbf_set_str(dst, text, 2, PBF_RNDN);

    free(text);
    mpfr_free_str(digits);
    return ret;
}

/* hassan: Reproduce the input known to trigger pbf_exp adaptive retry. */
static int make_retry_input(pbf_ptr retry)
{
    mpfr_t midpoint, delta, target, x;
    int ret = -1;

    mpfr_inits2(4096, midpoint, delta, target, x, (mpfr_ptr)0);

    mpfr_set_ui(midpoint, 1, MPFR_RNDN);
    mpfr_set_ui_2exp(delta, 1, -512, MPFR_RNDN);
    mpfr_add(midpoint, midpoint, delta, MPFR_RNDN);

    mpfr_set_ui_2exp(delta, 1, -2100, MPFR_RNDN);
    mpfr_sub(target, midpoint, delta, MPFR_RNDN);

    mpfr_log(x, target, MPFR_RNDN);
    ret = mpfr_to_pbf_exact(retry, x);

    mpfr_clears(x, target, delta, midpoint, (mpfr_ptr)0);
    return ret;
}

static void *test_alloc(size_t n)
{
    void *p;

    alloc_calls++;

    if (trace_allocations) {
        fprintf(stderr,
                "ALLOC: call=%zu size=%zu bytes\n",
                alloc_calls, n);
    }

    if (alloc_calls == fail_at) {
        fprintf(stderr,
                "INJECTED FAILURE: call=%zu size=%zu bytes\n",
                alloc_calls, n);
        return NULL;
    }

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

static int check_case(
    pbf_srcptr x,
    const char *name,
    pbf_prec_t result_precision,
    size_t max_samples
)
{
    pbf_t result;
    size_t baseline_allocs;
    int baseline_rc;
    int failures = 0;


    pbf_init2(result, result_precision);

    printf("\n===== %s =====\n", name);

    /* Establish the successful allocation count. */
    pbf_set_ui(result, 7, PBF_RNDN);

    install_allocator(0);
    trace_allocations = 0;
    baseline_rc = pbf_exp(result, x, PBF_RNDN);
    baseline_allocs = alloc_calls;
    restore_allocator();


    if (baseline_rc == -2) {
        printf("FAIL: baseline pbf_exp returned -2\n");
        failures++;
        goto cleanup;
    }

    if (baseline_allocs == 0 ||
        successful_allocs != baseline_allocs ||
        free_calls != successful_allocs) {
        printf("FAIL: invalid baseline allocation accounting: "
               "calls=%zu successful=%zu frees=%zu\n",
               baseline_allocs, successful_allocs, free_calls);
        failures++;
        goto cleanup;
    }

    printf("Baseline: %zu allocations, all released\n", baseline_allocs);




    size_t samples = baseline_allocs;
        if (max_samples != 0 && samples > max_samples)
            samples = max_samples;

    for (size_t k = 1; k <= samples; ++k) {
        size_t i;

        if (samples == baseline_allocs) {
            i = k;
        } else if (samples == 1) {
            i = 1;
        } else {
            i = 1 + (k - 1) * (baseline_allocs - 1) / (samples - 1);
        }
        int rc;

        pbf_set_ui(result, 7, PBF_RNDN);
        install_allocator(i);

        rc = pbf_exp(result, x, PBF_RNDN);

        /* Capture allocator counters before restoring the callbacks. */
        size_t calls = alloc_calls;
        size_t successful = successful_allocs;
        size_t frees = free_calls;

        restore_allocator();

        if (rc != -2) {
            printf("FAIL: allocation %zu: expected -2, got %d\n",
                   i, rc);
            failures++;
        }

        if (calls != i) {
            printf("FAIL: allocation %zu: expected %zu calls, got %zu\n",
                   i, i, calls);
            failures++;
        }

        if (successful != i - 1) {
            printf("FAIL: allocation %zu: expected %zu successful "
                   "allocations, got %zu\n",
                   i, i - 1, successful);
            failures++;
        }

        if (frees != successful) {
            printf("FAIL: allocation %zu: expected %zu frees, got %zu\n",
                   i, successful, frees);
            failures++;
        }

        if (pbf_cmp_ui(result, 7) != 0) {
            printf("FAIL: allocation %zu modified the destination\n", i);
            failures++;
        }

        if (rc == -2 && calls == i &&
            successful == i - 1 && frees == successful &&
            pbf_cmp_ui(result, 7) == 0) {
            printf("PASS: allocation failure point %zu\n", i);
        }
    }

cleanup:
    restore_allocator();
    pbf_clear(result);

    printf("%s: %d failures\n",
           failures ? "FAILED" : "PASSED", failures);

    return failures;
}

int main(void)
{
    pbf_t positive, negative, retry;
    int failures = 0;

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    pbf_init2(positive, 512);
    pbf_init2(negative, 512);
    pbf_init2(retry, 2048);

    if (make_retry_input(retry) != 0) {
        printf("FAIL: could not construct adaptive-retry input\n");
        pbf_clear(retry);
        pbf_clear(negative);
        pbf_clear(positive);
        return 1;
    }

    if (pbf_set_str(positive, "0.125", 10, PBF_RNDN) != 0 ||
        pbf_set_str(negative, "-0.125", 10, PBF_RNDN) != 0) {
        printf("FAIL: could not initialize test inputs\n");
        pbf_clear(negative);
        pbf_clear(positive);
        return 1;
    }


    int num = 64;
    printf("===== pbf_exp allocation-failure test =====\n");

    failures += check_case(
        negative, "Negative input — heap workspace", 16384, num);
    failures += check_case(
        retry, "Adaptive-retry input", 512, num);
    failures += check_case(
        positive, "Positive input", 512, num);

    pbf_clear(retry);
    pbf_clear(negative);
    pbf_clear(positive);
    restore_allocator();

    printf("\nTotal allocation-failure test: %s (%d failures)\n",
           failures ? "FAILED" : "PASSED", failures);

    return failures ? 1 : 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t alloc_calls;
static size_t successful_allocs;
static size_t free_calls;
static size_t fail_at;

static void *test_alloc(size_t n)
{
    void *p;

    alloc_calls++;

    if (alloc_calls == fail_at)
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

int main(void)
{
    pbf_t a, lo, hi;
    size_t baseline_allocs;
    int failures = 0;
    int rc;

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    pbf_init2(a, 512);
    pbf_init2(lo, 4096);
    pbf_init2(hi, 4096);

    if (pbf_set_ui_2exp(a, 1, -2, PBF_RNDN) != 0) {
        fprintf(stderr, "FAIL: input initialization\n");
        failures++;
        goto cleanup;
    }

    /*
     * Establish the successful allocation count.
     * All PocketBignum objects are initialized before injection.
     */
    pbf_set_ui(lo, 17, PBF_RNDN);
    pbf_set_ui(hi, 19, PBF_RNDN);

    install_allocator(0);

    rc = pbf_exp_taylor_interval(lo, hi, a);

    baseline_allocs = alloc_calls;

    restore_allocator();

    if (rc != 0) {
        fprintf(stderr, "FAIL: baseline returned %d\n", rc);
        failures++;
        goto cleanup;
    }

    if (baseline_allocs == 0 ||
        successful_allocs != baseline_allocs ||
        free_calls != successful_allocs) {
        fprintf(stderr,
                "FAIL: baseline allocation accounting: "
                "calls=%zu successful=%zu frees=%zu\n",
                baseline_allocs, successful_allocs, free_calls);
        failures++;
        goto cleanup;
    }

    printf("Baseline allocations: %zu\n", baseline_allocs);

    /*
     * Inject failure at every allocation point.
     */
    for (size_t i = 1; i <= baseline_allocs; ++i) {
        size_t calls, successful, frees;

        pbf_set_ui(lo, 17, PBF_RNDN);
        pbf_set_ui(hi, 19, PBF_RNDN);

        install_allocator(i);

        rc = pbf_exp_taylor_interval(lo, hi, a);

        calls = alloc_calls;
        successful = successful_allocs;
        frees = free_calls;

        restore_allocator();

        if (rc != -2) {
            fprintf(stderr,
                    "FAIL: point %zu: expected -1, got %d\n",
                    i, rc);
            failures++;
        }

        if (calls != i) {
            fprintf(stderr,
                    "FAIL: point %zu: expected %zu calls, got %zu\n",
                    i, i, calls);
            failures++;
        }

        if (successful != i - 1 || frees != successful) {
            fprintf(stderr,
                    "FAIL: point %zu: successful=%zu frees=%zu\n",
                    i, successful, frees);
            failures++;
        }

        if (pbf_cmp_ui(lo, 17) != 0 ||
            pbf_cmp_ui(hi, 19) != 0) {
            fprintf(stderr,
                    "FAIL: point %zu: destination modified\n", i);
            failures++;
        }

        if (rc == -1 &&
            calls == i &&
            successful == i - 1 &&
            frees == successful &&
            pbf_cmp_ui(lo, 17) == 0 &&
            pbf_cmp_ui(hi, 19) == 0) {
            printf("PASS: failure point %zu\n", i);
        }
    }

cleanup:
    restore_allocator();

    pbf_clear(hi);
    pbf_clear(lo);
    pbf_clear(a);

    printf("\nTaylor allocation-failure test: %s (%d failures)\n",
           failures ? "FAILED" : "PASSED", failures);

    return failures ? 1 : 0;
}

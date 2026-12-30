
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t fail_at;
static size_t alloc_calls;
static size_t successful_allocs;
static size_t free_calls;

static void *test_alloc(size_t n)
{
    alloc_calls++;

    if (alloc_calls == fail_at)
        return NULL;

    void *p = malloc(n);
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

static void reset_allocator(size_t fail)
{
    fail_at = fail;
    alloc_calls = 0;
    successful_allocs = 0;
    free_calls = 0;

    pbn_set_memory_functions(test_alloc, test_realloc, test_free);
}

static int check_failure(
    const char *name,
    size_t failure_point,
    int (*run)(void)
)
{
    reset_allocator(failure_point);

    int rc = run();

    pbn_set_memory_functions(old_alloc, old_realloc, old_free);

    if (rc != -1) {
        printf("FAIL: %s allocation %zu: expected -1, got %d\n",
               name, failure_point, rc);
        return 1;
    }

    if (alloc_calls != failure_point) {
        printf("FAIL: %s allocation %zu: expected %zu allocation calls, got %zu\n",
               name, failure_point, failure_point, alloc_calls);
        return 1;
    }

    if (successful_allocs != failure_point - 1) {
        printf("FAIL: %s allocation %zu: expected %zu successful allocations, got %zu\n",
               name, failure_point, failure_point - 1, successful_allocs);
        return 1;
    }

    if (free_calls != successful_allocs) {
        printf("FAIL: %s allocation %zu: expected %zu frees, got %zu\n",
               name, failure_point, successful_allocs, free_calls);
        return 1;
    }

    printf("PASS: %s allocation failure point %zu\n",
           name, failure_point);
    return 0;
}

static pbf_t nx, nlo, nhi;
static pbf_t es, elo;

static int run_normalized(void)
{
    return pbf_log_normalized_s_interval(nlo, nhi, nx);
}

static int run_endpoint(void)
{
    return pbf_log_atanh_endpoint(elo, es, 8, 0);
}

int main(void)
{
    int failures = 0;

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    /*
     * 512-bit values require more than PBF_TMPN limbs,
     * forcing heap allocation in the log-specific helpers.
     */
    pbf_init2(nx, 512);
    pbf_init2(nlo, 512);
    pbf_init2(nhi, 512);

    pbf_init2(es, 512);
    pbf_init2(elo, 512);

    pbf_set_ui(nx, 1, PBF_RNDN);
    /* hassan: Nonzero input inside the endpoint's |s| <= 1/3 domain. */
    if (pbf_set_str(es, "0.25", 10, PBF_RNDN) != 0) {
        printf("FAIL: could not initialize endpoint input\n");
        return 1;
    }

    printf("===== Log helper allocation-failure test =====\n");

    /* pbf_log_normalized_s_interval() allocates six temporaries. */
    for (size_t i = 1; i <= 6; ++i)
        failures += check_failure("normalized_s", i, run_normalized);

    /* pbf_log_atanh_endpoint() allocates six temporaries. */
    for (size_t i = 1; i <= 6; ++i)
        failures += check_failure("atanh_endpoint", i, run_endpoint);

    pbf_clear(nx);
    pbf_clear(nlo);
    pbf_clear(nhi);
    pbf_clear(es);
    pbf_clear(elo);

    printf("\nAllocation-failure test: %s (%d failures)\n",
           failures ? "FAILED" : "PASSED", failures);

    return failures ? 1 : 0;
}

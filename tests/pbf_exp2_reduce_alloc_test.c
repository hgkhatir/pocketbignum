#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <limits.h>

#define INPUT_PREC 512
#define WORK_PREC 512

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

/* hassan: Sweep every recoverable allocation failure in exp range reduction.
 *
 * The remainder endpoints are documented as nontransactional:
 * a failure during the second endpoint commit may leave the first
 * endpoint modified. The certified integer k must remain unchanged.
 */
static void test_allocation_failures(void)
{
    pbf_t x, rlo, rhi;
    size_t baseline;
    int rc;
    long k;

    pbf_init2(x, INPUT_PREC);
    pbf_init2(rlo, WORK_PREC);
    pbf_init2(rhi, WORK_PREC);

    CHECK(pbf_set_ui(x, 123, PBF_RNDN) >= 0,
          "construct reducer input");

    CHECK(pbf_set_ui(rlo, 17, PBF_RNDN) >= 0,
          "initialize lower endpoint");

    CHECK(pbf_set_ui(rhi, 19, PBF_RNDN) >= 0,
          "initialize upper endpoint");

    /* Establish the successful allocation baseline. */
    k = LONG_MIN;

    install_allocator(0);
    rc = pbf_exp2_reduce(&k, rlo, rhi, x, WORK_PREC);

    baseline = alloc_calls;
    restore_allocator();

    CHECK(rc == 0, "allocation baseline succeeds");
    CHECK(baseline > 0, "reducer uses heap allocations");
    CHECK(successful_allocs == baseline,
          "baseline allocation accounting");
    CHECK(free_calls == successful_allocs,
          "baseline frees all temporary allocations");

    if (rc != 0 || baseline == 0 ||
        successful_allocs != baseline ||
        free_calls != successful_allocs) {
        printf("Cannot continue allocation-failure sweep.\n");
        goto cleanup;
    }

    printf("Reducer allocation baseline: %zu\n", baseline);

    /* Fail each allocation in turn. */
    for (size_t i = 1; i <= baseline; ++i) {
        size_t calls, successful, frees;

        k = LONG_MIN;

        install_allocator(i);
        rc = pbf_exp2_reduce(&k, rlo, rhi, x, WORK_PREC);

        calls = alloc_calls;
        successful = successful_allocs;
        frees = free_calls;

        restore_allocator();

        CHECK(rc == -2,
              "injected allocation failure returns -2");

        CHECK(calls == i,
              "selected allocation failure point reached");

        CHECK(successful == i - 1,
              "only earlier allocations succeed");

        CHECK(frees == successful,
              "all successful temporary allocations are freed");

        CHECK(k == LONG_MIN,
              "k remains unchanged after allocation failure");

        if (rc == -2 &&
            calls == i &&
            successful == i - 1 &&
            frees == successful &&
            k == LONG_MIN) {
            printf("PASS: allocation failure point %zu\n", i);
        } else {
            printf("FAIL DETAIL: point=%zu rc=%d calls=%zu "
                   "successful=%zu frees=%zu k=%ld\n",
                   i, rc, calls, successful, frees, k);
        }
    }

cleanup:
    restore_allocator();

    pbf_clear(x);
    pbf_clear(rlo);
    pbf_clear(rhi);
}

int main(void)
{
    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    test_allocation_failures();

    restore_allocator();

    printf("\nchecks=%u failures=%u limb_bits=%d\n",
           checks, failures, PBN_B);

    return failures ? 1 : 0;
}

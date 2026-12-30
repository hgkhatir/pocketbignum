
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define DEN_PREC 256
#define RESULT_PREC 13000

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

int main(void)
{
    pbf_t denominator, result;
    size_t baseline;
    int rc;

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    pbf_init2(denominator, DEN_PREC);
    pbf_init2(result, RESULT_PREC);

    /* hassan: A multi-limb positive denominator for the division path. */
    rc = pbf_set_str(
        denominator,
        "123456789012345678901234567890123456789",
        10,
        PBF_RNDN
    );

    CHECK(rc == 0, "construct exact denominator");

    if (rc != 0)
        goto cleanup;

    /* Establish the successful allocation count. */
    pbf_set_ui(result, 7, PBF_RNDN);

    install_allocator(0);
    rc = pbf_exp2_reciprocal_try(
        result, pbf_view_of(denominator), PBF_RNDN
    );
    baseline = alloc_calls;
    restore_allocator();

    CHECK(rc != -2, "baseline reciprocal succeeds");
    CHECK(baseline > 0, "reciprocal exercises heap workspace");
    CHECK(successful_allocs == baseline,
          "baseline allocation accounting");
    CHECK(free_calls == successful_allocs,
          "baseline releases all temporary allocations");

    if (rc == -2 || baseline == 0 ||
        successful_allocs != baseline ||
        free_calls != successful_allocs)
        goto cleanup;

    printf("Baseline allocations: %zu\n", baseline);

    for (size_t i = 1; i <= baseline; ++i) {
        size_t calls, successful, frees;

        pbf_set_ui(result, 7, PBF_RNDN);

        install_allocator(i);
        rc = pbf_exp2_reciprocal_try(
            result, pbf_view_of(denominator), PBF_RNDN
        );

        calls = alloc_calls;
        successful = successful_allocs;
        frees = free_calls;
        restore_allocator();

        CHECK(rc == -2, "allocation failure returns -2");
        CHECK(calls == i, "failure point was reached");
        CHECK(successful == i - 1,
              "only allocations before failure succeed");
        CHECK(frees == successful,
              "all earlier allocations are released");
        CHECK(pbf_cmp_ui(result, 7) == 0,
              "destination unchanged after allocation failure");

        if (rc == -2 && calls == i &&
            successful == i - 1 && frees == successful &&
            pbf_cmp_ui(result, 7) == 0)
            printf("PASS: allocation failure point %zu\n", i);
    }

cleanup:
    restore_allocator();
    pbf_clear(result);
    pbf_clear(denominator);

    printf("checks=%u failures=%u limbs=%d\n",
           checks, failures, PBN_B);

    return failures ? 1 : 0;
}

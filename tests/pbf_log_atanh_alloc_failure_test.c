#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static size_t alloc_calls;
static size_t free_calls;
static size_t outstanding;
static size_t fail_alloc_at;
static size_t failures;

static void *test_alloc(size_t n)
{
    alloc_calls++;

    if (fail_alloc_at && alloc_calls == fail_alloc_at)
        return NULL;

    void *p = malloc(n ? n : 1);

    if (p)
        outstanding++;

    return p;
}

static void *test_realloc(void *p, size_t old_size, size_t new_size)
{
    (void)old_size;

    void *q = realloc(p, new_size ? new_size : 1);

    return q;
}

static void test_free(void *p, size_t n)
{
    (void)n;

    if (p) {
        free_calls++;

        if (outstanding)
            outstanding--;

        free(p);
    }
}

static void check(int condition, const char *message)
{
    if (!condition) {
        failures++;
        printf("FAIL: %s\n", message);
    } else {
        printf("PASS: %s\n", message);
    }
}

static void test_failure_at(size_t position)
{
    pbf_t s, out;

    size_t start_alloc;
    size_t start_free;
    size_t baseline_outstanding;

    char message[160];

    pbf_init2(s, 512);
    pbf_init2(out, 512);

    pbf_set_ui(s, 1, PBF_RNDN);
    pbf_div_ui(s, s, 4, PBF_RNDN);

    /* A sentinel to detect unintended output modification. */
    pbf_set_ui(out, 42, PBF_RNDN);

    baseline_outstanding = outstanding;

    start_alloc = alloc_calls;
    start_free = free_calls;

    /*
     * Fail the selected temporary allocation.
     * At 512-bit precision, all six log temporaries require heap storage.
     */
    fail_alloc_at = start_alloc + position;

    int rc = pbf_log_atanh_endpoint(
        out, s, 10, 0
    );

    fail_alloc_at = 0;

    snprintf(message, sizeof(message),
             "allocation %zu returns failure", position);
    check(rc == -1, message);

    snprintf(message, sizeof(message),
             "allocation %zu was attempted", position);
    check(alloc_calls - start_alloc == position, message);

    snprintf(message, sizeof(message),
             "allocation %zu preserves output", position);
    check(pbf_cmp_ui(out, 42) == 0, message);

    snprintf(message, sizeof(message),
             "allocation %zu frees all earlier temporaries", position);
    check(free_calls - start_free == position - 1, message);

    snprintf(message, sizeof(message),
             "allocation %zu restores outstanding allocation count",
             position);
    check(outstanding == baseline_outstanding, message);

    pbf_clear(out);
    pbf_clear(s);
}

static void test_successful_precision(pbf_prec_t precision)
{
    pbf_t s, out;

    size_t start_alloc;
    size_t start_free;
    size_t baseline_outstanding;

    char message[160];

    fail_alloc_at = 0;

    pbf_init2(s, precision);
    pbf_init2(out, precision);

    pbf_set_ui(s, 1, PBF_RNDN);
    pbf_div_ui(s, s, 4, PBF_RNDN);
    pbf_set_ui(out, 42, PBF_RNDN);

    baseline_outstanding = outstanding;
    start_alloc = alloc_calls;
    start_free = free_calls;

    int rc = pbf_log_atanh_endpoint(out, s, 10, 0);

    snprintf(message, sizeof(message),
             "%ld-bit endpoint succeeds",
             (long)precision);
    check(rc == 0, message);

    snprintf(message, sizeof(message),
             "%ld-bit endpoint allocates six temporaries",
             (long)precision);
    check(alloc_calls - start_alloc == 6, message);

    snprintf(message, sizeof(message),
             "%ld-bit endpoint frees six temporaries",
             (long)precision);
    check(free_calls - start_free == 6, message);

    snprintf(message, sizeof(message),
             "%ld-bit endpoint produces a positive result",
             (long)precision);
    check(pbf_cmp_ui(out, 0) > 0, message);

    snprintf(message, sizeof(message),
             "%ld-bit endpoint restores outstanding allocation count",
             (long)precision);
    check(outstanding == baseline_outstanding, message);

    pbf_clear(out);
    pbf_clear(s);

    snprintf(message, sizeof(message),
             "%ld-bit objects release all allocations",
             (long)precision);
    check(outstanding == 0, message);
}


int main(void)
{
    void *(*old_alloc)(size_t);
    void *(*old_realloc)(void *, size_t, size_t);
    void (*old_free)(void *, size_t);

    pbn_get_memory_functions(
        &old_alloc, &old_realloc, &old_free
    );

    pbn_set_memory_functions(
        test_alloc, test_realloc, test_free
    );

    printf("===== Atanh endpoint allocation-failure tests =====\n");

    printf("PBF_TMPN: %d\n", PBF_TMPN);
    printf("512-bit limb count: %ld\n",
           (long)PBF_NLIMBS(512));

    check(PBF_NLIMBS(512) > PBF_TMPN,
          "512-bit temporaries require heap allocation");

    for (size_t position = 1; position <= 6; ++position) {
        printf("\n--- Failure at temporary allocation %zu ---\n",
               position);

        test_failure_at(position);
    }

    printf("\n===== Successful heap-allocation tests =====\n");

        test_successful_precision(512);
        test_successful_precision(1024);
        test_successful_precision(4096);


    check(outstanding == 0,
          "all test allocations released");

    pbn_set_memory_functions(
        old_alloc, old_realloc, old_free
    );




    printf("\n===== SUMMARY =====\n");
    printf("Allocations: %zu\n", alloc_calls);
    printf("Frees: %zu\n", free_calls);
    printf("Outstanding: %zu\n", outstanding);
    printf("Failures: %zu\n", failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}


#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

/*
 * Header union ensures that the returned allocation is suitably aligned
 * for any C object.
 */
typedef union {
    max_align_t alignment;
    struct {
        size_t size;
    } info;
} allocation_header;

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t alloc_calls;
static size_t realloc_calls;
static size_t free_calls;
static size_t live_blocks;
static size_t size_mismatches;

static void *tracking_alloc(size_t n)
{
    if (n > SIZE_MAX - sizeof(allocation_header))
        return NULL;

    allocation_header *h =
        (allocation_header *)malloc(sizeof(*h) + n);

    if (!h)
        return NULL;

    h->info.size = n;

    alloc_calls++;
    live_blocks++;

    return (void *)(h + 1);
}

static void *tracking_realloc(
    void *ptr,
    size_t old_size,
    size_t new_size
)
{
    (void)old_size;

    if (!ptr)
        return tracking_alloc(new_size);

    if (new_size > SIZE_MAX - sizeof(allocation_header))
        return NULL;

    if (new_size == 0) {
        allocation_header *h =
            ((allocation_header *)ptr) - 1;

        free(h);
        free_calls++;
        live_blocks--;
        return NULL;
    }

    allocation_header *h =
        ((allocation_header *)ptr) - 1;

    allocation_header *new_h =
        (allocation_header *)realloc(
            h, sizeof(*h) + new_size
        );

    if (!new_h)
        return NULL;

    new_h->info.size = new_size;
    realloc_calls++;

    return (void *)(new_h + 1);
}

static void tracking_free(void *ptr, size_t n)
{
    if (!ptr)
        return;

    allocation_header *h =
        ((allocation_header *)ptr) - 1;

    if (h->info.size != n)
        size_mismatches++;

    free_calls++;
    live_blocks--;

    free(h);
}

int main(void)
{
    int failures = 0;
    int normalized_rc;
    int endpoint_rc;

    pbf_t x, slo, shi;
    pbf_t s, endpoint_lo, endpoint_hi;

    /*
     * Initialize public objects using the original allocator.
     */
    pbf_init2(x, 512);
    pbf_init2(slo, 512);
    pbf_init2(shi, 512);

    pbf_init2(s, 512);
    pbf_init2(endpoint_lo, 512);
    pbf_init2(endpoint_hi, 512);

    if (pbf_set_str(x, "1.5", 10, PBF_RNDN) != 0 ||
        pbf_set_str(s, "0.25", 10, PBF_RNDN) != 0) {
        printf("Input initialization failed\n");
        failures++;
        goto cleanup_objects;
    }

    /*
     * Save the original allocator and install the tracking allocator.
     */
    pbn_get_memory_functions(
        &old_alloc, &old_realloc, &old_free
    );

    alloc_calls = 0;
    realloc_calls = 0;
    free_calls = 0;
    live_blocks = 0;
    size_mismatches = 0;

    pbn_set_memory_functions(
        tracking_alloc,
        tracking_realloc,
        tracking_free
    );

    printf("===== Successful custom allocator test =====\n");

    /*
     * Both helpers use heap-backed temporaries at 512-bit precision.
     */
    normalized_rc =
        pbf_log_normalized_s_interval(slo, shi, x);

    endpoint_rc =
        pbf_log_atanh_endpoint(
            endpoint_lo, s, 8, 0
        );

    /*
     * Restore the original allocator before any public object cleanup.
     */
    pbn_set_memory_functions(
        old_alloc, old_realloc, old_free
    );

    if (normalized_rc != 0) {
        printf("FAIL: normalized_s returned %d\n",
               normalized_rc);
        failures++;
    } else {
        printf("PASS: normalized_s completed\n");
    }

    if (endpoint_rc != 0) {
        printf("FAIL: atanh_endpoint returned %d\n",
               endpoint_rc);
        failures++;
    } else {
        printf("PASS: atanh_endpoint completed\n");
    }

    printf("\nAllocator statistics:\n");
    printf("  allocations:       %zu\n", alloc_calls);
    printf("  reallocations:     %zu\n", realloc_calls);
    printf("  frees:             %zu\n", free_calls);
    printf("  outstanding blocks:%zu\n", live_blocks);
    printf("  size mismatches:   %zu\n", size_mismatches);

    if (alloc_calls == 0) {
        printf("FAIL: tracking allocator was not used\n");
        failures++;
    }

    if (alloc_calls != free_calls) {
        printf("FAIL: allocation/free count mismatch\n");
        failures++;
    }

    if (live_blocks != 0) {
        printf("FAIL: memory leak detected\n");
        failures++;
    }

    if (size_mismatches != 0) {
        printf("FAIL: allocation size mismatch detected\n");
        failures++;
    }

cleanup_objects:
    pbf_clear(x);
    pbf_clear(slo);
    pbf_clear(shi);

    pbf_clear(s);
    pbf_clear(endpoint_lo);
    pbf_clear(endpoint_hi);

    printf("\nCustom allocator test: %s (%d failures)\n",
           failures ? "FAILED" : "PASSED", failures);

    return failures ? 1 : 0;
}

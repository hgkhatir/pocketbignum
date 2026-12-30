#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define DIGITS 13000
#define MAX_TRACKED 10000

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

typedef struct {
    void *ptr;
    size_t size;
} allocation_record;

static allocation_record records[MAX_TRACKED];
static size_t live_count;
static size_t allocation_calls;
static size_t free_calls;
static size_t realloc_calls;
static size_t size_errors;

static size_t fail_alloc_size;
static size_t fail_realloc_size;
static size_t injected_alloc_failures;
static size_t injected_realloc_failures;

static allocation_record *find_record(void *p)
{
    for (size_t i = 0; i < MAX_TRACKED; i++)
        if (records[i].ptr == p)
            return &records[i];

    return NULL;
}

static void *test_alloc(size_t n)
{
    allocation_calls++;

    if (fail_alloc_size && n == fail_alloc_size) {
        injected_alloc_failures++;
        return NULL;
    }

    void *p = malloc(n);
    if (!p)
        return NULL;

    for (size_t i = 0; i < MAX_TRACKED; i++) {
        if (!records[i].ptr) {
            records[i].ptr = p;
            records[i].size = n;
            live_count++;
            return p;
        }
    }

    fprintf(stderr, "FAIL: allocation tracking table exhausted\n");
    free(p);
    abort();
}

static void *test_realloc(void *p, size_t old_size, size_t new_size)
{
    realloc_calls++;

    allocation_record *rec = find_record(p);

    if (!rec || rec->size != old_size) {
        size_errors++;
        return NULL;
    }

    if (fail_realloc_size && new_size == fail_realloc_size) {
        injected_realloc_failures++;
        return NULL;
    }

    void *q = realloc(p, new_size);
    if (!q)
        return NULL;

    rec->ptr = q;
    rec->size = new_size;

    return q;
}

static void test_free(void *p, size_t n)
{
    if (!p)
        return;

    allocation_record *rec = find_record(p);

    if (!rec) {
        size_errors++;
        free(p);
        return;
    }

    if (rec->size != n)
        size_errors++;

    rec->ptr = NULL;
    rec->size = 0;

    live_count--;
    free_calls++;
    free(p);
}

static void reset_tracking(void)
{
    memset(records, 0, sizeof(records));

    live_count = 0;
    allocation_calls = 0;
    free_calls = 0;
    realloc_calls = 0;
    size_errors = 0;

    injected_alloc_failures = 0;
    injected_realloc_failures = 0;

    fail_alloc_size = 0;
    fail_realloc_size = 0;
}

static void install_allocator(void)
{
    reset_tracking();
    pbn_set_memory_functions(test_alloc, test_realloc, test_free);
}

static void restore_allocator(void)
{
    pbn_set_memory_functions(old_alloc, old_realloc, old_free);
}

static int check_failure(
    const char *name,
    size_t alloc_failure_size,
    size_t realloc_failure_size
)
{
    pbf_t x;
    pbf_exp_t exponent = 0;

    pbf_init2(x, 256);
    if (pbf_set_str(x, "1.25", 10, PBF_RNDN) != 0) {
        fprintf(stderr, "FAIL: could not initialize test input\n");
        pbf_clear(x);
        return 1;
    }

    install_allocator();

    fail_alloc_size = alloc_failure_size;
    fail_realloc_size = realloc_failure_size;

    char *result = pbf_get_str(
        NULL, &exponent, 3, DIGITS, x, PBF_RNDN
    );

    size_t injected_alloc = injected_alloc_failures;
    size_t injected_realloc = injected_realloc_failures;
    size_t remaining = live_count;
    size_t errors = size_errors;
    size_t frees = free_calls;
    size_t reallocs = realloc_calls;

    restore_allocator();

    int failures = 0;

    if (result != NULL) {
        fprintf(stderr, "FAIL: %s returned a string instead of NULL\n", name);
        pbf_free_str(result);
        failures++;
    }

    if (alloc_failure_size && injected_alloc != 1) {
        fprintf(stderr, "FAIL: %s did not inject its allocation failure\n", name);
        failures++;
    }

    if (realloc_failure_size && injected_realloc != 1) {
        fprintf(stderr, "FAIL: %s did not inject its realloc failure\n", name);
        failures++;
    }

    if (remaining != 0) {
        fprintf(stderr, "FAIL: %s leaked %zu allocations\n", name, remaining);
        failures++;
    }

    if (errors != 0) {
        fprintf(stderr, "FAIL: %s had %zu allocator size/pointer errors\n",
                name, errors);
        failures++;
    }


    if (realloc_failure_size && reallocs == 0) {
        fprintf(stderr, "FAIL: %s did not attempt output shrinking\n", name);
        failures++;
    }

    if (!failures)
        printf("PASS: %s (frees=%zu, reallocs=%zu)\n",
               name, frees, reallocs);

    pbf_clear(x);
    return failures;
}

static int check_success(void)
{
    pbf_t x;
    pbf_exp_t exponent = 0;

    pbf_init2(x, 256);
    if (pbf_set_str(x, "1.25", 10, PBF_RNDN) != 0) {
        pbf_clear(x);
        return 1;
    }

    install_allocator();

    char *result = pbf_get_str(
        NULL, &exponent, 3, DIGITS, x, PBF_RNDN
    );

    int failures = 0;

    if (!result) {
        fprintf(stderr, "FAIL: successful formatting returned NULL\n");
        failures++;
    } else {
        if (strlen(result) != DIGITS) {
            fprintf(stderr, "FAIL: expected %d digits, got %zu\n",
                    DIGITS, strlen(result));
            failures++;
        }

        pbf_free_str(result);
    }

    size_t remaining = live_count;
    size_t errors = size_errors;
    size_t calls = realloc_calls;

    restore_allocator();

    if (remaining != 0) {
        fprintf(stderr, "FAIL: successful formatting leaked %zu allocations\n",
                remaining);
        failures++;
    }

    if (errors != 0) {
        fprintf(stderr, "FAIL: successful formatting had %zu allocator errors\n",
                errors);
        failures++;
    }

    if (calls == 0) {
        fprintf(stderr, "FAIL: expected output-buffer shrinking realloc\n");
        failures++;
    }

    if (!failures)
        puts("PASS: successful formatting and exact-size cleanup");

    pbf_clear(x);
    return failures;
}

int main(void)
{
    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    int failures = 0;

    failures += check_failure(
        "output allocation failure",
        DIGITS + 2, 0
    );

    failures += check_failure(
        "temporary digit allocation failure",
        DIGITS + 4, 0
    );

    failures += check_failure(
        "output shrink realloc failure",
        0, DIGITS + 1
    );

    failures += check_success();

    printf("\nChecks: 4\nFailures: %d\n", failures);

    return failures ? 1 : 0;
}

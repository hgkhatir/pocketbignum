#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

static unsigned abort_count;
static unsigned alloc_count;

static void test_abort(const char *msg)
{
    ++abort_count;
    (void)msg;
}

static void *fail_second_alloc(size_t n)
{
    ++alloc_count;
    if (alloc_count == 2)
        return NULL;
    return malloc(n);
}

#define PBN_ABORT(msg) test_abort(msg)
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static unsigned checks;
static unsigned failures;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

int main(void)
{
    pbf_t a = {{0}}, b = {{0}}, c = {{0}};
    void *(*old_alloc)(size_t);
    void *(*old_realloc)(void *, size_t, size_t);
    void (*old_free)(void *, size_t);

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);
    pbn_set_memory_functions(fail_second_alloc, NULL, NULL);

    pbf_inits2(127, a, b, c, (pbf_ptr)NULL);

    CHECK(alloc_count == 3, "all three allocations attempted");
    CHECK(abort_count == 1, "one allocation failure reported");

    CHECK(a[0]._mpfr_d != NULL, "first object initialized");
    CHECK(b[0]._mpfr_d == NULL, "second object remains uninitialized");
    CHECK(c[0]._mpfr_d != NULL, "third object initialized after failure");

    CHECK(a[0]._mpfr_prec == 127, "first precision committed");
    CHECK(b[0]._mpfr_prec == 0, "second precision unchanged");
    CHECK(c[0]._mpfr_prec == 127, "third precision committed");

    /* Restore callbacks before cleanup. All successful allocations used malloc. */
    pbn_set_memory_functions(old_alloc, old_realloc, old_free);

    /* Safe because all three structures were zero-initialized. */
    pbf_clears(a, b, c, (pbf_ptr)NULL);

    CHECK(a[0]._mpfr_d == NULL, "first object cleaned up");
    CHECK(b[0]._mpfr_d == NULL, "failed object remains clearable");
    CHECK(c[0]._mpfr_d == NULL, "third object cleaned up");

    printf("Checks: %u\n", checks);
    printf("Failures: %u\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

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

static void *fail_alloc(size_t n)
{
    (void)n;
    ++alloc_count;
    return NULL;
}

#define PBN_ABORT(msg) test_abort(msg)
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
    } \
} while (0)

static unsigned checks;
static unsigned failures;

int main(void)
{
    pbf_t x = {{0}};
    void *(*old_alloc)(size_t);
    void *(*old_realloc)(void *, size_t, size_t);
    void (*old_free)(void *, size_t);

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);

    /* Inject one allocation failure. */
    pbn_set_memory_functions(fail_alloc, NULL, NULL);
    pbf_init2(x, 127);

    CHECK(alloc_count == 1, "allocation callback invoked once");
    CHECK(abort_count == 1, "abort hook invoked once");
    CHECK(x[0]._mpfr_d == NULL, "failed init leaves data pointer unchanged");
    CHECK(x[0]._mpfr_prec == 0, "failed init leaves precision unchanged");
    CHECK(x[0]._mpfr_sign == 0, "failed init leaves sign unchanged");
    CHECK(x[0]._mpfr_exp == 0, "failed init leaves exponent unchanged");

    /* Restore callbacks before any successful allocation. */
    pbn_set_memory_functions(old_alloc, old_realloc, old_free);

    pbf_init2(x, 127);
    CHECK(pbf_get_prec(x) == 127, "initialization succeeds after restoring allocator");
    CHECK(pbf_sgn(x) == 0, "successfully initialized value is zero");
    pbf_clear(x);

    printf("Checks: %u\n", checks);
    printf("Failures: %u\n", failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

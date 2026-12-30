#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t abort_calls;

static void test_abort(const char *msg)
{
    (void)msg;
    abort_calls++;
}

#define PBN_ABORT(msg) test_abort(msg)

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static void *(*old_alloc)(size_t);
static void *(*old_realloc)(void *, size_t, size_t);
static void (*old_free)(void *, size_t);

static size_t alloc_calls;
static size_t realloc_calls;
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
    realloc_calls++;

    if (fail_alloc_at && alloc_calls + realloc_calls == fail_alloc_at)
        return NULL;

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

static void reset_counts(void)
{
    alloc_calls = 0;
    realloc_calls = 0;
    free_calls = 0;
    fail_alloc_at = 0;
    abort_calls = 0;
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

static void test_successful_lifecycle(void)
{
    reset_counts();

    pbf_t a, b;
    pbf_init2(a, 512);
    pbf_init2(b, 512);

    check(alloc_calls == 2, "two 512-bit objects allocate two buffers");

    pbf_set_ui(a, 123456789UL, PBF_RNDN);
    pbf_set_ui(b, 987654321UL, PBF_RNDN);

    pbf_clear(b);
    pbf_clear(a);

    check(outstanding == 0, "all object allocations released");
    check(free_calls == 2, "two object buffers freed");

    /* Clear is expected to tolerate an already-cleared object. */
    pbf_clear(a);
    check(outstanding == 0, "clearing an already-cleared object is harmless");
}

static void test_init_allocation_failure(void)
{
    reset_counts();

    pbf_t x;

    /* hassan: Establish a known state to verify transactional initialization. */
    x[0]._mpfr_prec = 53;
    x[0]._mpfr_sign = 1;
    x[0]._mpfr_exp = PBF_EXP_NAN;
    x[0]._mpfr_d = NULL;

    fail_alloc_at = 1;
    pbf_init2(x, 512);

    check(abort_calls == 1,
          "failed initialization invokes the abort handler");

    check(x[0]._mpfr_prec == 53 &&
          x[0]._mpfr_sign == 1 &&
          x[0]._mpfr_exp == PBF_EXP_NAN &&
          x[0]._mpfr_d == NULL,
          "failed initialization leaves object unchanged");

    check(outstanding == 0,
          "failed initialization leaves no tracked allocation");
}

static void test_set_prec_reallocation_failure(void)
{
    reset_counts();

    pbf_t x;
    pbf_init2(x, 512);

    pbf_set_ui(x, 123456789UL, PBF_RNDN);

    pbn_limb *old_ptr = FPTR(x);
    pbf_prec_t old_prec = FPREC(x);
    pbf_sign_t old_sign = FSIGN(x);
    pbf_exp_t old_exp = FEXP(x);

    size_t old_bytes =
        (size_t)PBF_NLIMBS(FPREC(x)) * sizeof(pbn_limb);
    pbn_limb *old_data = malloc(old_bytes);

    if (!old_data) {
        fprintf(stderr, "test snapshot allocation failed\n");
        exit(EXIT_FAILURE);
    }

    memcpy(old_data, old_ptr, old_bytes);

    /*
     * One allocation has occurred. The next allocation operation
     * is the reallocation inside pbf_set_prec().
     */
    fail_alloc_at = alloc_calls + realloc_calls + 1;

    pbf_set_prec(x, 1024);

    check(abort_calls == 1,
          "failed precision reallocation invokes the abort handler");

    check(FPTR(x) == old_ptr,
          "failed precision reallocation preserves original pointer");

    check(FPREC(x) == old_prec &&
          FSIGN(x) == old_sign &&
          FEXP(x) == old_exp,
          "failed precision reallocation preserves object metadata");

    check(memcmp(FPTR(x), old_data, old_bytes) == 0,
          "failed precision reallocation preserves numerical data");

    free(old_data);
    pbf_clear(x);

    check(outstanding == 0,
          "failed precision reallocation leaves no memory leak");
}


/* hassan: Verify successful pbf_set_prec() paths. */
static void test_set_prec_same_limb_count(void)
{
    reset_counts();

    pbf_t x;
    pbf_init2(x, 512);
    pbf_set_ui(x, 123456789UL, PBF_RNDN);

    pbn_limb *old_ptr = FPTR(x);

    pbf_set_prec(x, 500);

    check(FPTR(x) == old_ptr,
          "same-limb precision change preserves allocation pointer");
    check(FPREC(x) == 500 && FEXP(x) == PBF_EXP_NAN,
          "same-limb precision change updates precision and resets value");
    check(alloc_calls == 1 && realloc_calls == 0,
          "same-limb precision change performs no new allocation");

    pbf_clear(x);
    check(outstanding == 0,
          "same-limb precision change releases allocation");
}

static void test_set_prec_reallocation_success(void)
{
    reset_counts();

    pbf_t x;
    pbf_init2(x, 512);
    pbf_set_ui(x, 123456789UL, PBF_RNDN);

    reset_counts();
    pbf_set_prec(x, 1024);

    check(realloc_calls == 1,
          "different-limb precision change calls reallocator");
    check(FPREC(x) == 1024 && FPTR(x) != NULL,
          "successful reallocation installs new precision and storage");
    check(FEXP(x) == PBF_EXP_NAN,
          "successful reallocation resets numerical value");

    pbf_clear(x);
    check(outstanding == 0,
          "successful precision reallocation releases allocation");
}

static void test_set_prec_null_storage(void)
{
    reset_counts();

    pbf_t x = {{0}};

    pbf_set_prec(x, 512);

    check(alloc_calls == 1 && realloc_calls == 0,
          "null-storage precision change allocates a new buffer");
    check(FPTR(x) != NULL && FPREC(x) == 512,
          "null-storage precision change initializes pointer and precision");
    check(FEXP(x) == PBF_EXP_NAN,
          "null-storage precision change initializes value as NaN");

    pbf_clear(x);
    check(outstanding == 0,
          "null-storage precision change releases allocation");
}


int main(void)
{
    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);
    pbn_set_memory_functions(test_alloc, test_realloc, test_free);

    printf("===== PocketBignum allocator tests =====\n");

    test_successful_lifecycle();
    test_init_allocation_failure();
    test_set_prec_reallocation_failure();
    test_set_prec_same_limb_count();
    test_set_prec_reallocation_success();
    test_set_prec_null_storage();

    pbn_set_memory_functions(old_alloc, old_realloc, old_free);

    printf("\nFailures: %zu\n", failures);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

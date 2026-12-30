#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* hassan: Test-only abort hook to verify fail-stop behavior in a child. */
static void test_abort(const char *msg);
#define PBN_ABORT(msg) test_abort(msg)

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int checks;
static int failures;
static int alloc_calls;
static int fail_alloc;

static void test_abort(const char *msg)
{
    (void)msg;
    _Exit(77);
}

static void *test_alloc(size_t n)
{
    alloc_calls++;
    if (fail_alloc)
        return NULL;
    return malloc(n);
}

static void *test_realloc(void *p, size_t old_size, size_t new_size)
{
    (void)old_size;
    return realloc(p, new_size);
}

static void test_free(void *p, size_t n)
{
    (void)n;
    free(p);
}

#define CHECK(name, condition) do { \
    checks++; \
    if (!(condition)) { \
        failures++; \
        fprintf(stderr, "FAIL: %s\n", name); \
    } \
} while (0)

static int same_value(pbf_srcptr a, pbf_srcptr b)
{
    pbn_size n = PBF_NLIMBS(FPREC(a));

    if (FEXP(a) != FEXP(b) || FSIGN(a) != FSIGN(b))
        return 0;

    return memcmp(FPTR(a), FPTR(b),
                  (size_t)n * sizeof(pbn_limb)) == 0;
}

static int test_heap_overlap(void)
{
    pbf_t x, ref;
    pbn_size n;
    pbn_limb *src;
    int rc;
    int before;

    pbf_init2(x, (pbf_prec_t)((PBN_STACK_LIMBS + 8) * PBN_B));
    pbf_init2(ref, (pbf_prec_t)((PBN_STACK_LIMBS + 8) * PBN_B));

    n = PBF_NLIMBS(FPREC(x));
    src = calloc((size_t)n, sizeof(*src));

    if (!src) {
        pbf_clear(ref);
        pbf_clear(x);
        return 0;
    }

    /* A normalized source with several nonzero limbs. */
    src[0] = 3;
    src[n / 2] = 7;
    src[n - 1] = PBN_HIGHBIT;

    memcpy(FPTR(x), src, (size_t)n * sizeof(*src));

    pbn_set_memory_functions(test_alloc, test_realloc, test_free);
    fail_alloc = 0;
    before = alloc_calls;

    rc = pbf_round(ref, 1, src, n, 0, 0, PBF_RNDN, 1);
    CHECK("independent reference rounding", rc == 0);

    rc = pbf_round(x, 1, FPTR(x), n, 0, 0, PBF_RNDN, 1);
    CHECK("overlap heap rounding", rc == 0);
    CHECK("overlap heap allocation used", alloc_calls > before);
    CHECK("overlap result matches reference", same_value(x, ref));

    pbn_set_memory_functions(NULL, NULL, NULL);

    free(src);
    pbf_clear(ref);
    pbf_clear(x);
    return 1;
}

static int test_heap_allocation_failure(void)
{
    pid_t pid;
    int status;

    pid = fork();

    if (pid < 0)
        return 0;

    if (pid == 0) {
        pbf_t x;
        pbn_size n;

        pbf_init2(x, (pbf_prec_t)((PBN_STACK_LIMBS + 8) * PBN_B));
        n = PBF_NLIMBS(FPREC(x));

        memset(FPTR(x), 0, (size_t)n * sizeof(pbn_limb));
        FPTR(x)[n - 1] = PBN_HIGHBIT;

        pbn_set_memory_functions(test_alloc, test_realloc, test_free);
        fail_alloc = 1;

        /* Must enter the heap overlap-copy path and fail-stop. */
        (void)pbf_round(x, 1, FPTR(x), n, 0, 0, PBF_RNDN, 1);

        _Exit(1); /* Unexpected: allocation failure did not stop execution. */
    }

    if (waitpid(pid, &status, 0) != pid)
        return 0;

    CHECK("allocation failure invokes abort hook",
          WIFEXITED(status) && WEXITSTATUS(status) == 77);

    return 1;
}

/* hassan: Test pbf_round exponent-overflow protection. */
static int test_round_exponent_overflow(void)
{
    pbf_t x;
    pbn_limb src[1] = { PBN_HIGHBIT };
    pbn_limb saved[PBF_TMPN];
    pbn_size n;
    long saved_exp;
    int saved_sign;
    int rc;

    pbf_init2(x, 128);
    n = PBF_NLIMBS(FPREC(x));

    pbf_set_ui(x, 123, PBF_RNDN);
    saved_exp = FEXP(x);
    saved_sign = FSIGN(x);
    memcpy(saved, FPTR(x), (size_t)n * sizeof(pbn_limb));

    /* e + L would overflow LONG_MAX. */
    rc = pbf_round(x, 1, src, 1, LONG_MAX, 0, PBF_RNDN, 0);
    CHECK("positive exponent overflow returns -2", rc == -2);
    CHECK("positive overflow preserves exponent", FEXP(x) == saved_exp);
    CHECK("positive overflow preserves sign", FSIGN(x) == saved_sign);
    CHECK("positive overflow preserves mantissa",
          memcmp(saved, FPTR(x), (size_t)n * sizeof(pbn_limb)) == 0);

    /* e + L == LONG_MAX; rounding carry must not increment it. */
    rc = pbf_round(x, 1, src, 1, LONG_MAX - PBN_B, 0,
                   PBF_RNDN, 0);
    CHECK("LONG_MAX exponent returns -2", rc == -2);
    CHECK("LONG_MAX preserves destination",
          FEXP(x) == saved_exp && FSIGN(x) == saved_sign &&
          memcmp(saved, FPTR(x), (size_t)n * sizeof(pbn_limb)) == 0);

    pbf_clear(x);
    return 1;
}

/* hassan: Verify checked exponent overflow retains MPFR overflow semantics. */
static int test_round_checked_overflow(void)
{
    pbf_t x;
    pbn_limb src[1] = { PBN_HIGHBIT };
    int rc;

    pbf_init2(x, 128);

    rc = pbf_round(x, 1, src, 1,
                   (long)PBF_EMAX - (long)PBN_B + 1,
                   0, PBF_RNDZ, 1);

    CHECK("checked overflow returns negative ternary", rc == -1);
    CHECK("checked overflow saturates at EMAX", FEXP(x) == PBF_EMAX);

    pbf_clear(x);
    return 1;
}
/* hassan: Invalid pbf_round_try arguments must not modify the destination. */
static int test_round_try_invalid_arguments(void)
{
    pbf_t x;
    pbn_limb src[1] = { PBN_HIGHBIT };
    pbn_limb saved[PBF_TMPN];
    pbn_size n;
    long saved_exp;
    int saved_sign;
    int rc;

    pbf_init2(x, 128);
    n = PBF_NLIMBS(FPREC(x));

    pbf_set_ui(x, 123, PBF_RNDN);
    saved_exp = FEXP(x);
    saved_sign = FSIGN(x);
    memcpy(saved, FPTR(x), (size_t)n * sizeof(pbn_limb));

    rc = pbf_round_try(x, 1, src, -1, 0, 0, PBF_RNDN, 1);
    CHECK("negative mn rejected", rc == -2);

    rc = pbf_round_try(x, 0, src, 1, 0, 0, PBF_RNDN, 1);
    CHECK("invalid sign rejected", rc == -2);

    rc = pbf_round_try(x, 1, src, 1, 0, 0, (pbf_rnd_t)99, 1);
    CHECK("invalid rounding mode rejected", rc == -2);

    CHECK("invalid arguments preserve destination",
          FEXP(x) == saved_exp && FSIGN(x) == saved_sign &&
          memcmp(saved, FPTR(x), (size_t)n * sizeof(pbn_limb)) == 0);

    pbf_clear(x);
    return 1;
}
int main(void)
{
    pbn_set_memory_functions(test_alloc, test_realloc, test_free);
    CHECK("unchecked exponent overflow test setup",
              test_round_exponent_overflow());

        CHECK("checked exponent overflow test setup",
              test_round_checked_overflow());
    CHECK("heap overlap test setup", test_heap_overlap());
    CHECK("heap failure test setup", test_heap_allocation_failure());
    CHECK("invalid argument test setup",
              test_round_try_invalid_arguments());
    pbn_set_memory_functions(NULL, NULL, NULL);

    printf("checks=%d failures=%d\n", checks, failures);
    return failures != 0;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gmp.h>

static size_t alloc_calls;
static size_t successful_allocs;
static size_t free_calls;
static size_t fail_at;

static void *test_alloc(size_t n) {
    void *p;
    alloc_calls++;
    if (alloc_calls == fail_at)
        return NULL;
    p = malloc(n);
    if (p) successful_allocs++;
    return p;
}

static void *test_realloc(void *p, size_t old_size, size_t new_size) {
    (void)old_size;
    return realloc(p, new_size);
}

static void test_free(void *p, size_t n) {
    (void)n;
    if (p) {
        free_calls++;
        free(p);
    }
}

static void reset_allocator(size_t failure) {
    alloc_calls = 0;
    successful_allocs = 0;
    free_calls = 0;
    fail_at = failure;
}

static void random_limbs(pbn_limb *p, size_t n, unsigned *state) {
    size_t i;
    for (i = 0; i < n; i++) {
        *state ^= *state << 13;
        *state ^= *state >> 17;
        *state ^= *state << 5;
#if PBN_LIMB_BITS == 64
        p[i] = ((pbn_limb)*state << 32) |
               (pbn_limb)(*state * 2654435761u);
#else
        p[i] = (pbn_limb)*state;
#endif
    }
    p[n - 1] |= 1;
}

static int compare_product(
    const char *name,
    const pbn_limb *a, size_t an,
    const pbn_limb *b, size_t bn,
    const pbn_limb *r, size_t rn
) {
    mpz_t za, zb, expected, actual;
    int ok;

    mpz_inits(za, zb, expected, actual, NULL);

    mpz_import(za, an, -1, sizeof(pbn_limb), 0, 0, a);
    mpz_import(zb, bn, -1, sizeof(pbn_limb), 0, 0, b);
    mpz_import(actual, rn, -1, sizeof(pbn_limb), 0, 0, r);

    mpz_mul(expected, za, zb);
    ok = mpz_cmp(expected, actual) == 0;

    if (!ok)
        fprintf(stderr, "FAIL: %s GMP comparison\n", name);

    mpz_clears(za, zb, expected, actual, NULL);
    return ok;
}

static int test_mul(
    const char *name,
    size_t an, size_t bn,
    unsigned *state
) {
    pbn_limb *a = calloc(an, sizeof(*a));
    pbn_limb *b = calloc(bn, sizeof(*b));
    pbn_limb *r = calloc(an + bn, sizeof(*r));
    int rc, ok;

    if (!a || !b || !r) {
        fprintf(stderr, "Test setup allocation failed\n");
        free(a); free(b); free(r);
        return 0;
    }

    random_limbs(a, an, state);
    random_limbs(b, bn, state);

    reset_allocator(0);
    rc = pbn_n_mul_try(r, a, an, b, bn);

    ok = rc == 0 &&
         compare_product(name, a, an, b, bn, r, an + bn) &&
         alloc_calls == 1 &&
         successful_allocs == 1 &&
         free_calls == 1;

    if (!ok)
        fprintf(stderr,
                "FAIL: %s rc=%d alloc=%zu success=%zu free=%zu\n",
                name, rc, alloc_calls, successful_allocs, free_calls);

    free(a); free(b); free(r);
    return ok;
}

static int test_sqr(size_t n, unsigned *state) {
    pbn_limb *a = calloc(n, sizeof(*a));
    pbn_limb *r = calloc(2 * n, sizeof(*r));
    int rc, ok;

    if (!a || !r) {
        fprintf(stderr, "Test setup allocation failed\n");
        free(a); free(r);
        return 0;
    }

    random_limbs(a, n, state);

    reset_allocator(0);
    rc = pbn_n_sqr_try(r, a, n);

    ok = rc == 0 &&
         compare_product("48-limb square", a, n, a, n, r, 2 * n) &&
         alloc_calls == 1 &&
         successful_allocs == 1 &&
         free_calls == 1;

    if (!ok)
        fprintf(stderr,
                "FAIL: square rc=%d alloc=%zu success=%zu free=%zu\n",
                rc, alloc_calls, successful_allocs, free_calls);

    free(a); free(r);
    return ok;
}

static int test_allocation_failure(void) {
    pbn_limb a[32] = {0};
    pbn_limb b[32] = {0};
    pbn_limb r[64];
    size_t i;
    int rc, ok = 1;

    for (i = 0; i < 32; i++) {
        a[i] = (pbn_limb)(i + 1);
        b[i] = (pbn_limb)(i + 3);
    }

    for (i = 0; i < 64; i++)
        r[i] = (pbn_limb)0xA5A5A5A5u;

    reset_allocator(1);
    rc = pbn_n_mul_try(r, a, 32, b, 32);

    if (rc != -1 || alloc_calls != 1 ||
        successful_allocs != 0 || free_calls != 0) {
        fprintf(stderr, "FAIL: multiplication allocation failure contract\n");
        ok = 0;
    }

    for (i = 0; i < 64; i++) {
        if (r[i] != (pbn_limb)0xA5A5A5A5u) {
            fprintf(stderr, "FAIL: output modified after allocation failure\n");
            ok = 0;
            break;
        }
    }

    return ok;
}

static int test_square_allocation_failure(void) {
    pbn_limb a[48] = {0};
    pbn_limb r[96];
    size_t i;
    int rc, ok = 1;

    for (i = 0; i < 48; i++)
        a[i] = (pbn_limb)(i + 1);

    for (i = 0; i < 96; i++)
        r[i] = (pbn_limb)0xA5A5A5A5u;

    reset_allocator(1);
    rc = pbn_n_sqr_try(r, a, 48);

    if (rc != -1 || alloc_calls != 1 ||
        successful_allocs != 0 || free_calls != 0) {
        fprintf(stderr, "FAIL: square allocation failure contract\n");
        ok = 0;
    }

    for (i = 0; i < 96; i++) {
        if (r[i] != (pbn_limb)0xA5A5A5A5u) {
            fprintf(stderr, "FAIL: square output modified on allocation failure\n");
            ok = 0;
            break;
        }
    }

    return ok;
}

int main(void) {
    unsigned state = 0x12345678u;
    int checks = 0, failures = 0;

    pbn_set_memory_functions(test_alloc, test_realloc, test_free);

    checks++; failures += !test_mul("balanced 32x32", 32, 32, &state);
    checks++; failures += !test_mul("unbalanced 63x32", 63, 32, &state);
    checks++; failures += !test_sqr(48, &state);
    checks++; failures += !test_allocation_failure();
    checks++; failures += !test_mul("unbalanced 65x32", 65, 32, &state);
    checks++; failures += !test_square_allocation_failure();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? 1 : 0;
}

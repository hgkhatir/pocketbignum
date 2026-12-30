#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <mpfr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PREC 2048
#define DECIMAL_DIGITS 720

static size_t alloc_calls;
static size_t successful_allocs;
static size_t free_calls;
static size_t fail_at;

static void *test_alloc(size_t n)
{
    void *p;
    alloc_calls++;

    if (alloc_calls == fail_at)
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

static void reset_allocator(size_t failure)
{
    alloc_calls = 0;
    successful_allocs = 0;
    free_calls = 0;
    fail_at = failure;
}

static int signum(int x)
{
    return (x > 0) - (x < 0);
}

static mpfr_rnd_t mpfr_rounding(pbf_rnd_t rnd)
{
    switch (rnd) {
        case PBF_RNDN: return MPFR_RNDN;
        case PBF_RNDZ: return MPFR_RNDZ;
        case PBF_RNDU: return MPFR_RNDU;
        case PBF_RNDD: return MPFR_RNDD;
        case PBF_RNDA: return MPFR_RNDA;
        default:       return MPFR_RNDN;
    }
}

static void make_decimal(char *s, char integer_part, unsigned seed)
{
    size_t i;

    s[0] = integer_part;
    s[1] = '.';

    for (i = 0; i < DECIMAL_DIGITS; i++) {
        seed = seed * 1664525u + 1013904223u;
        s[i + 2] = (char)('0' + (seed >> 28) % 10);
    }

    s[DECIMAL_DIGITS + 2] = '\0';
}

static int set_pair(
    pbf_ptr a, pbf_ptr b,
    mpfr_ptr ma, mpfr_ptr mb,
    const char *sa, const char *sb
)
{
    if (pbf_set_str(a, sa, 10, PBF_RNDN) != 0 ||
        pbf_set_str(b, sb, 10, PBF_RNDN) != 0)
        return 0;

    if (mpfr_set_str(ma, sa, 10, MPFR_RNDN) != 0 ||
        mpfr_set_str(mb, sb, 10, MPFR_RNDN) != 0)
        return 0;

    return 1;
}

static int compare_result(
    const char *name,
    pbf_srcptr actual,
    mpfr_srcptr expected,
    int pbf_tern,
    int mpfr_tern
)
{
    pbf_exp_t pe;
    mpfr_exp_t me;
    char *ps;
    char *ms;
    int ok;

    ps = pbf_get_str(NULL, &pe, 2, PREC, actual, PBF_RNDN);
    ms = mpfr_get_str(NULL, &me, 2, PREC, expected, MPFR_RNDN);

    if (!ps || !ms) {
        fprintf(stderr, "FAIL: %s conversion\n", name);
        if (ps) pbf_free_str(ps);
        if (ms) mpfr_free_str(ms);
        return 0;
    }

    ok = pe == me &&
         strcmp(ps, ms) == 0 &&
         signum(pbf_tern) == signum(mpfr_tern);

    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", name);
        fprintf(stderr, "  PBF : %s @ %ld ternary=%d\n",
                ps, (long)pe, pbf_tern);
        fprintf(stderr, "  MPFR: %s @ %ld ternary=%d\n",
                ms, (long)me, mpfr_tern);
    }

    pbf_free_str(ps);
    mpfr_free_str(ms);
    return ok;
}

static int test_rounding_modes(
    pbf_ptr a, pbf_ptr b, pbf_ptr r,
    mpfr_ptr ma, mpfr_ptr mb, mpfr_ptr mr
)
{
    static const pbf_rnd_t modes[] = {
        PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA
    };

    size_t i;
    int checks = 0, failures = 0;

    for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        pbf_rnd_t rnd = modes[i];
        mpfr_rnd_t mrnd = mpfr_rounding(rnd);
        int pt, mt;

        pt = pbf_mul(r, a, b, rnd);
        mt = mpfr_mul(mr, ma, mb, mrnd);

        checks++;
        if (!compare_result("FFT multiplication / rounding",
                            r, mr, pt, mt))
            failures++;
    }

    printf("Rounding: %d checks, %d failures\n", checks, failures);
    return failures;
}

static int test_aliasing(
    pbf_ptr a, pbf_ptr b, pbf_ptr r,
    mpfr_ptr ma, mpfr_ptr mb, mpfr_ptr mr,
    const char *sa, const char *sb
)
{
    static const pbf_rnd_t modes[] = {
        PBF_RNDN, PBF_RNDZ, PBF_RNDU, PBF_RNDD, PBF_RNDA
    };

    size_t i;
    int checks = 0, failures = 0;

    for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        pbf_rnd_t rnd = modes[i];
        mpfr_rnd_t mrnd = mpfr_rounding(rnd);
        int pt, mt;

        /* r == a */
        if (!set_pair(a, b, ma, mb, sa, sb))
            return failures + 1;

        pt = pbf_mul(a, a, b, rnd);
        mt = mpfr_mul(mr, ma, mb, mrnd);

        checks++;
        if (!compare_result("alias r == a", a, mr, pt, mt))
            failures++;

        /* r == b */
        if (!set_pair(a, b, ma, mb, sa, sb))
            return failures + 1;

        pt = pbf_mul(b, a, b, rnd);
        mt = mpfr_mul(mr, ma, mb, mrnd);

        checks++;
        if (!compare_result("alias r == b", b, mr, pt, mt))
            failures++;

        /* a == b: multiplication becomes squaring */
        if (!set_pair(a, b, ma, mb, sa, sb))
            return failures + 1;

        pt = pbf_mul(r, a, a, rnd);
        mt = mpfr_mul(mr, ma, ma, mrnd);

        checks++;
        if (!compare_result("alias a == b (square)", r, mr, pt, mt))
            failures++;
    }

    printf("Aliasing: %d checks, %d failures\n", checks, failures);
    return failures;
}

static int test_fft_allocation_failure(
    pbf_ptr a, pbf_ptr b, pbf_ptr r,
    const char *sa, const char *sb
)
{
    int rc, ok;

    pbf_set_ui(r, 7, PBF_RNDN);

    pbn_set_memory_functions(test_alloc, test_realloc, test_free);
    reset_allocator(1);

    rc = pbf_mul(r, a, b, PBF_RNDN);

    pbn_set_memory_functions(
        pbn_def_alloc, pbn_def_realloc, pbn_def_free
    );

    ok = rc == -2 &&
         alloc_calls == 1 &&
         successful_allocs == 0 &&
         free_calls == 0 &&
         pbf_cmp_ui(r, 7) == 0;

    if (!ok) {
        fprintf(stderr,
                "FAIL: FFT allocation failure rc=%d alloc=%zu "
                "success=%zu free=%zu\n",
                rc, alloc_calls, successful_allocs, free_calls);
    } else {
        printf("PASS: FFT allocation failure preserves destination\n");
    }

    (void)sa;
    (void)sb;
    return !ok;
}

int main(void)
{
    pbf_t a, b, r;
    mpfr_t ma, mb, mr;
    char sa[DECIMAL_DIGITS + 3];
    char sb[DECIMAL_DIGITS + 3];
    int failures = 0;

    make_decimal(sa, '1', 0x12345678u);
    make_decimal(sb, '2', 0x87654321u);

    pbf_init2(a, PREC);
    pbf_init2(b, PREC);
    pbf_init2(r, PREC);

    mpfr_init2(ma, PREC);
    mpfr_init2(mb, PREC);
    mpfr_init2(mr, PREC);

    if (!set_pair(a, b, ma, mb, sa, sb)) {
        fprintf(stderr, "FAIL: input conversion\n");
        failures++;
        goto cleanup;
    }

    if (pbf_view_of(a).mn < 32 || pbf_view_of(b).mn < 32) {
        fprintf(stderr, "FAIL: operands did not reach FFT threshold\n");
        failures++;
        goto cleanup;
    }

    printf("Operand limbs: %ld x %ld\n",
           (long)pbf_view_of(a).mn, (long)pbf_view_of(b).mn);

    failures += test_rounding_modes(a, b, r, ma, mb, mr);
    failures += test_aliasing(a, b, r, ma, mb, mr, sa, sb);
    failures += test_fft_allocation_failure(a, b, r, sa, sb);

cleanup:
    pbf_clear(a);
    pbf_clear(b);
    pbf_clear(r);

    mpfr_clear(ma);
    mpfr_clear(mb);
    mpfr_clear(mr);

    printf("\nTotal failures: %d\n", failures);
    return failures ? 1 : 0;
}

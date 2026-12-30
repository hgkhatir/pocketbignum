#include <gmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

typedef struct {
    const char *name;
    pbn_size nn;
    pbn_size dn;
} test_case;

static uint64_t rng_state = UINT64_C(0x9e3779b97f4a7c15);

static uint64_t next_random(void)
{
    uint64_t x = rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    rng_state = x;
    return x * UINT64_C(0x2545F4914F6CDD1D);
}

static pbn_limb random_limb(void)
{
#if PBN_LIMB_BITS == 64
    return (pbn_limb)next_random();
#else
    return (pbn_limb)(next_random() >> 32);
#endif
}

static void import_limbs(mpz_t dst, const pbn_limb *src, size_t count)
{
    mpz_import(dst, count, -1, sizeof(pbn_limb), 0, 0, src);
}

static int check_case(const test_case *tc)
{
    pbn_size qn = tc->nn - tc->dn + 1;
    pbn_limb *np = NULL, *dp = NULL, *qp = NULL, *rp = NULL;
    mpz_t n, d, expected_q, expected_r, actual_q, actual_r;
    int ok = 0;

    np = calloc((size_t)tc->nn, sizeof(*np));
    dp = calloc((size_t)tc->dn, sizeof(*dp));
    qp = calloc((size_t)qn, sizeof(*qp));
    rp = calloc((size_t)tc->dn, sizeof(*rp));

    if (!np || !dp || !qp || !rp) {
        fprintf(stderr, "Allocation failure in test %s\n", tc->name);
        goto cleanup_arrays;
    }

    for (pbn_size i = 0; i < tc->nn; ++i)
        np[i] = random_limb();

    for (pbn_size i = 0; i < tc->dn; ++i)
        dp[i] = random_limb();

    /* Ensure full-width, normalized, nonzero operands. */
    np[tc->nn - 1] |= (pbn_limb)1 << (PBN_LIMB_BITS - 1);
    dp[tc->dn - 1] |= (pbn_limb)1 << (PBN_LIMB_BITS - 1);

    mpz_inits(n, d, expected_q, expected_r, actual_q, actual_r, NULL);

    import_limbs(n, np, (size_t)tc->nn);
    import_limbs(d, dp, (size_t)tc->dn);

    mpz_tdiv_qr(expected_q, expected_r, n, d);

    /* Exercise the actual PocketBignum internal dispatch routine. */
    pbn_n_tdiv_qr(qp, rp, np, tc->nn, dp, tc->dn);

    import_limbs(actual_q, qp, (size_t)qn);
    import_limbs(actual_r, rp, (size_t)tc->dn);

    if (mpz_cmp(expected_q, actual_q) != 0 ||
        mpz_cmp(expected_r, actual_r) != 0) {
        gmp_printf("FAIL %s: quotient_equal=%d remainder_equal=%d\n",
                   tc->name,
                   mpz_cmp(expected_q, actual_q) == 0,
                   mpz_cmp(expected_r, actual_r) == 0);

        gmp_printf("  expected q = %Zd\n", expected_q);
        gmp_printf("  actual   q = %Zd\n", actual_q);
        gmp_printf("  expected r = %Zd\n", expected_r);
        gmp_printf("  actual   r = %Zd\n", actual_r);
        goto cleanup_mpz;
    }

    printf("PASS %s (nn=%ld, dn=%ld, quotient limbs=%ld)\n",
           tc->name, (long)tc->nn, (long)tc->dn, (long)qn);
    ok = 1;

cleanup_mpz:
    mpz_clears(n, d, expected_q, expected_r, actual_q, actual_r, NULL);

cleanup_arrays:
    free(np);
    free(dp);
    free(qp);
    free(rp);
    return ok;
}

int main(void)
{
    /*
     * m = nn - dn + 1
     *
     * Basecase:
     *   m < 70, or divisor < 70 limbs.
     *
     * Divide-and-conquer:
     *   m >= 70, dn >= 70, and dn <= 2*m.
     *
     * Unbalanced:
     *   m >= 70 and dn > 2*m.
     */
    static const test_case cases[] = {
        { "basecase_below_quotient_threshold", 137, 70 }, /* m=68 */
        { "basecase_at_divisor_threshold",      69, 69 }, /* m=1 */
        { "basecase_below_dc_divrem_threshold", 169, 101 },/* m=69 */

        { "dc_at_quotient_threshold",           169, 100 },/* m=70 */
        { "dc_above_quotient_threshold",        171, 100 },/* m=72 */
        { "dc_at_divisor_threshold",            139, 70 }, /* m=70 */
        { "dc_larger_operands",                  420, 180 },/* m=241 */

        { "unbalanced_below_threshold",         207, 139 },/* m=69 */
        { "unbalanced_at_threshold",            210, 141 },/* m=70 */
        { "unbalanced_above_threshold",         213, 143 },/* m=71 */
        { "unbalanced_larger_operands",         700, 500 } /* m=201 */
    };

    unsigned passed = 0;
    unsigned failed = 0;

    printf("PocketBignum integer division vs GMP\n");
    printf("Limb width: %d bits\n", PBN_LIMB_BITS);

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (check_case(&cases[i]))
            passed++;
        else
            failed++;
    }

    printf("\nPassed: %u/%zu\n", passed,
           sizeof(cases) / sizeof(cases[0]));
    printf("Failed: %u\n", failed);

    return failed ? 1 : 0;
}

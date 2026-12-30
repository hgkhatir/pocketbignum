#include <gmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define GUARD ((pbn_limb)0xA5A5A5A5A5A5A5A5ULL)
#define ITERATIONS 20

static uint64_t rng_state = UINT64_C(0xD1B54A32D192ED03);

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

static int check_case(pbn_size nn, pbn_size dn)
{
    const pbn_size qn = nn - dn + 1;
    const pbn_size workspace_n = dn == 1 ? 0 : nn + 1 + dn;
    static const pbn_limb divisor_top_patterns[] = {
            ~(pbn_limb)0,                                  /* LIMB_MAX */
            ~(pbn_limb)1,                                  /* LIMB_MAX - 1 */
            (pbn_limb)1 << (PBN_LIMB_BITS - 1),            /* high bit */
            ((pbn_limb)1 << (PBN_LIMB_BITS - 1)) | 1       /* high bit + 1 */
        };

    pbn_limb *np = NULL, *dp = NULL;
    pbn_limb *qbuf = NULL, *rbuf = NULL, *wbuf = NULL;
    pbn_limb *qp, *rp, *workspace = NULL;

    mpz_t n, d, expected_q, expected_r, actual_q, actual_r;
    int mpz_initialized = 0;
    int ok = 0;

    np = calloc((size_t)nn, sizeof(*np));
    dp = calloc((size_t)dn, sizeof(*dp));
    qbuf = malloc(((size_t)qn + 2) * sizeof(*qbuf));
    rbuf = malloc(((size_t)dn + 2) * sizeof(*rbuf));

    if (workspace_n != 0)
        wbuf = malloc(((size_t)workspace_n + 2) * sizeof(*wbuf));

    if (!np || !dp || !qbuf || !rbuf ||
        (workspace_n != 0 && !wbuf)) {
        fprintf(stderr, "Allocation failure (nn=%ld, dn=%ld)\n",
                (long)nn, (long)dn);
        goto cleanup;
    }

    qp = qbuf + 1;
    rp = rbuf + 1;

    if (workspace_n != 0)
        workspace = wbuf + 1;

    mpz_inits(n, d, expected_q, expected_r, actual_q, actual_r, NULL);
    mpz_initialized = 1;

    for (int iteration = 0; iteration < ITERATIONS; ++iteration) {
        for (pbn_size i = 0; i < nn; ++i)
            np[i] = random_limb();

        for (pbn_size i = 0; i < dn; ++i)
            dp[i] = random_limb();

        /* Full-width, normalized, nonzero operands. */
        /* hassan: Exercise normalized divisor top-limb boundaries. */
        np[nn - 1] |= (pbn_limb)1 << (PBN_LIMB_BITS - 1);
        dp[dn - 1] = divisor_top_patterns[
            (size_t)iteration %
            (sizeof(divisor_top_patterns) / sizeof(divisor_top_patterns[0]))
        ];

        memset(qbuf, 0, ((size_t)qn + 2) * sizeof(*qbuf));
        memset(rbuf, 0, ((size_t)dn + 2) * sizeof(*rbuf));

        qbuf[0] = qbuf[qn + 1] = GUARD;
        rbuf[0] = rbuf[dn + 1] = GUARD;

        if (workspace_n != 0) {
            memset(wbuf, 0, ((size_t)workspace_n + 2) * sizeof(*wbuf));
            wbuf[0] = wbuf[workspace_n + 1] = GUARD;

            /*
             * Insufficient workspace must fail without modifying outputs.
             */
            for (pbn_size i = 0; i < qn; ++i)
                qp[i] = GUARD;
            for (pbn_size i = 0; i < dn; ++i)
                rp[i] = GUARD;

            if (pbn_n_tdiv_qr_basecase_ws(
                    qp, rp, np, nn, dp, dn,
                    workspace, workspace_n - 1) != -1) {
                fprintf(stderr, "Expected insufficient-workspace failure\n");
                goto cleanup;
            }


            for (pbn_size i = 0; i < qn; ++i) {
                if (qp[i] != GUARD) {
                    fprintf(stderr, "Quotient modified on workspace failure\n");
                    goto cleanup;
                }
            }

            for (pbn_size i = 0; i < dn; ++i) {
                if (rp[i] != GUARD) {
                    fprintf(stderr, "Remainder modified on workspace failure\n");
                    goto cleanup;
                }
            }
        }

        import_limbs(n, np, (size_t)nn);
        import_limbs(d, dp, (size_t)dn);
        mpz_tdiv_qr(expected_q, expected_r, n, d);

        if (pbn_n_tdiv_qr_basecase_ws(
                qp, rp, np, nn, dp, dn,
                workspace, workspace_n) != 0) {
            fprintf(stderr, "Kernel failed (nn=%ld, dn=%ld)\n",
                    (long)nn, (long)dn);
            goto cleanup;
        }

        /*
         * Verify the legacy wrapper against the same GMP reference.
         */
        pbn_n_tdiv_qr_basecase(qp, rp, np, nn, dp, dn);

        import_limbs(actual_q, qp, (size_t)qn);
        import_limbs(actual_r, rp, (size_t)dn);

        if (mpz_cmp(expected_q, actual_q) != 0 ||
            mpz_cmp(expected_r, actual_r) != 0) {
            fprintf(stderr,
                    "Legacy wrapper mismatch (nn=%ld, dn=%ld)\n",
                    (long)nn, (long)dn);
            goto cleanup;
        }

        if (qbuf[0] != GUARD || qbuf[qn + 1] != GUARD ||
            rbuf[0] != GUARD || rbuf[dn + 1] != GUARD) {
            fprintf(stderr, "Output guard corruption (nn=%ld, dn=%ld)\n",
                    (long)nn, (long)dn);
            goto cleanup;
        }

        if (workspace_n != 0 &&
            (wbuf[0] != GUARD || wbuf[workspace_n + 1] != GUARD)) {
            fprintf(stderr, "Workspace guard corruption (nn=%ld, dn=%ld)\n",
                    (long)nn, (long)dn);
            goto cleanup;
        }

        import_limbs(actual_q, qp, (size_t)qn);
        import_limbs(actual_r, rp, (size_t)dn);

        if (mpz_cmp(expected_q, actual_q) != 0 ||
            mpz_cmp(expected_r, actual_r) != 0) {
            gmp_printf("FAIL nn=%ld dn=%ld iteration=%d\n"
                       "expected q=%Zd\nactual q=%Zd\n"
                       "expected r=%Zd\nactual r=%Zd\n",
                       (long)nn, (long)dn, iteration,
                       expected_q, actual_q, expected_r, actual_r);
            goto cleanup;
        }
    }

    printf("PASS basecase_ws nn=%ld dn=%ld (%d iterations)\n",
           (long)nn, (long)dn, ITERATIONS);
    ok = 1;

cleanup:
    if (mpz_initialized)
        mpz_clears(n, d, expected_q, expected_r, actual_q, actual_r, NULL);

    free(np);
    free(dp);
    free(qbuf);
    free(rbuf);
    free(wbuf);
    return ok;
}

/* hassan: Deterministic quotient and remainder boundary tests. */
static int check_quotient_boundary_case(
    int quotient_kind,
    int nonzero_remainder
) {
    const pbn_size nn = quotient_kind == 0 ? 2 : 3;
    const pbn_size dn = 2;
    const pbn_size qn = nn - dn + 1;
    const pbn_size workspace_n = nn + 1 + dn;

    pbn_limb np[3] = { 0 };
    pbn_limb dp[2] = { 0 };
    pbn_limb qp[2] = { 0 };
    pbn_limb rp[2] = { 0 };
    pbn_limb workspace[6] = { 0 };

    mpz_t n, d, q, rem, expected_q, expected_r;
    size_t count;
    int ok = 0;

    mpz_inits(n, d, q, rem, expected_q, expected_r, NULL);

    /* D = 2^(PBN_LIMB_BITS - 1) * B + 17. */
    mpz_set_ui(d, 1);
    mpz_mul_2exp(d, d, PBN_LIMB_BITS - 1);
    mpz_mul_2exp(d, d, PBN_LIMB_BITS);
    mpz_add_ui(d, d, 17);

    if (quotient_kind == 0) {
        /* Q = 0, with N = D - 1. */
        mpz_set_ui(q, 0);
    } else if (quotient_kind == 1) {
        /* Q = 1. */
        mpz_set_ui(q, 1);
    } else {
        /* Q = PBN_LIMB_MAX, imported without width assumptions. */
        pbn_limb max_limb = ~(pbn_limb)0;
        mpz_import(q, 1, -1, sizeof(max_limb), 0, 0, &max_limb);
    }

    mpz_mul(n, d, q);

    if (nonzero_remainder) {
        mpz_sub_ui(rem, d, 1);
        mpz_add(n, n, rem);
    } else {
        mpz_set_ui(rem, 0);
    }

    /* Export operands into little-endian limb arrays. */
    memset(np, 0, sizeof(np));
    count = 0;
    mpz_export(np, &count, -1, sizeof(pbn_limb), 0, 0, n);
    if (count > (size_t)nn)
        goto cleanup;

    memset(dp, 0, sizeof(dp));
    count = 0;
    mpz_export(dp, &count, -1, sizeof(pbn_limb), 0, 0, d);
    if (count > (size_t)dn || count != (size_t)dn)
        goto cleanup;

    mpz_tdiv_qr(expected_q, expected_r, n, d);

    if (pbn_n_tdiv_qr_basecase_ws(
            qp, rp, np, nn, dp, dn,
            workspace, workspace_n) != 0) {
        fprintf(stderr, "Boundary kernel rejected quotient_kind=%d remainder=%d\n",
                quotient_kind, nonzero_remainder);
        goto cleanup;
    }

    {
        mpz_t actual_q, actual_r;
        mpz_inits(actual_q, actual_r, NULL);
        mpz_import(actual_q, (size_t)qn, -1,
                   sizeof(pbn_limb), 0, 0, qp);
        mpz_import(actual_r, (size_t)dn, -1,
                   sizeof(pbn_limb), 0, 0, rp);

        ok = mpz_cmp(expected_q, actual_q) == 0 &&
             mpz_cmp(expected_r, actual_r) == 0;

        if (!ok) {
            gmp_printf("Boundary mismatch: Q-kind=%d remainder=%d\n"
                       "Expected Q=%Zd R=%Zd\nActual Q=%Zd R=%Zd\n",
                       quotient_kind, nonzero_remainder,
                       expected_q, expected_r, actual_q, actual_r);
        }

        mpz_clears(actual_q, actual_r, NULL);
    }

cleanup:
    mpz_clears(n, d, q, rem, expected_q, expected_r, NULL);
    return ok;
}

static int check_invalid_arguments(void)
{
    pbn_limb n[2] = { 7, 1 };
    pbn_limb d[2] = { 3, 1 };
    pbn_limb q[2] = { GUARD, GUARD };
    pbn_limb r[2] = { GUARD, GUARD };
    pbn_limb workspace[5] = { 0 };

    if (pbn_n_tdiv_qr_basecase_ws(
            NULL, r, n, 2, d, 2, workspace, 5) != -1)
        return 0;

    if (pbn_n_tdiv_qr_basecase_ws(
            q, r, n, 2, d, 2, NULL, 5) != -1)
        return 0;

    if (pbn_n_tdiv_qr_basecase_ws(
            q, r, n, 2, d, 2, workspace, 0) != -1)
        return 0;

    d[1] = 0;
    if (pbn_n_tdiv_qr_basecase_ws(
            q, r, n, 2, d, 2, workspace, 5) != -1)
        return 0;

    if (q[0] != GUARD || q[1] != GUARD ||
        r[0] != GUARD || r[1] != GUARD)
        return 0;

    puts("PASS invalid arguments and zero divisor");
    return 1;
}

int main(void)
{
    static const pbn_size cases[][2] = {
        { 1, 1 },
        { 2, 1 },
        { 2, 2 },
        { 3, 2 },
        { 4, 3 },
        { 8, 4 },
        { 16, 8 },
        { 32, 2 },
        { 32, 16 },
        { 70, 35 },
        { 72, 70 },
        { 80, 79 }
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (!check_case(cases[i][0], cases[i][1]))
            return EXIT_FAILURE;
    }
    /* hassan: Exercise zero, one, and maximum one-limb quotients. */
        for (int qkind = 0; qkind < 3; ++qkind) {
            for (int remainder = 0; remainder < 2; ++remainder) {
                if (qkind == 0 && remainder == 0)
                    continue; /* Q=0, R=0 is the trivial zero numerator. */

                if (!check_quotient_boundary_case(qkind, remainder))
                    return EXIT_FAILURE;
            }
        }
    if (!check_invalid_arguments())
        return EXIT_FAILURE;

    puts("All basecase workspace tests passed.");
    return EXIT_SUCCESS;
}

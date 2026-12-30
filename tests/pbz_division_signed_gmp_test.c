#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static unsigned checks;
static unsigned failures;

static int set_from_mpz(pbz_ptr dst, mpz_srcptr src)
{
    size_t len = mpz_sizeinbase(src, 10) + 3;
    char *buf = malloc(len);
    int rc;

    if (!buf)
        return -1;

    mpz_get_str(buf, 10, src);
    rc = pbz_set_str(dst, buf, 10);
    free(buf);
    return rc;
}

static int equal_to_mpz(pbz_srcptr src, mpz_srcptr expected)
{
    size_t len = mpz_sizeinbase(expected, 10) + 4;
    char *buf = malloc(len);
    mpz_t actual;
    int equal = 0;

    if (!buf)
        return 0;

    if (!pbz_get_str(buf, 10, src))
        goto cleanup;

    mpz_init(actual);

    if (mpz_set_str(actual, buf, 10) == 0)
        equal = mpz_cmp(actual, expected) == 0;

    mpz_clear(actual);

cleanup:
    free(buf);
    return equal;
}

static void check_result(const char *name,
                         pbz_srcptr q, pbz_srcptr r,
                         mpz_srcptr expected_q, mpz_srcptr expected_r)
{
    int q_ok = equal_to_mpz(q, expected_q);
    int r_ok = equal_to_mpz(r, expected_r);

    checks++;

    if (!q_ok || !r_ok) {
        failures++;
        printf("FAIL %s: quotient=%d remainder=%d\n",
               name, q_ok, r_ok);
    }
}

static int check_case(unsigned bits_n, unsigned bits_d,
                      int sign_n, int sign_d, unsigned index)
{
    gmp_randstate_t state;
    mpz_t n, d, eq, er;
    pbz_t pn, pd, q, r, alias_n, alias_d, alias_out;
    char name[128];
    int ok = 0;

    gmp_randinit_mt(state);
    gmp_randseed_ui(state, 0x1234567UL + index);

    mpz_inits(n, d, eq, er, NULL);
    mpz_urandomb(n, state, bits_n);
    mpz_urandomb(d, state, bits_d);

    /* Force exact requested bit lengths and a nonzero divisor. */
    mpz_setbit(n, bits_n - 1);
    mpz_setbit(d, bits_d - 1);

    if (sign_n < 0) mpz_neg(n, n);
    if (sign_d < 0) mpz_neg(d, d);

    mpz_tdiv_qr(eq, er, n, d);

    pbz_inits(pn, pd, q, r, alias_n, alias_d, alias_out,
              (pbz_ptr)NULL);

    if (set_from_mpz(pn, n) != 0 || set_from_mpz(pd, d) != 0) {
        printf("Input conversion failed at case %u\n", index);
        goto cleanup;
    }

    /* Normal, non-aliasing operation. */
    pbz_tdiv_qr(q, r, pn, pd);
    snprintf(name, sizeof(name), "case%u_normal", index);
    check_result(name, q, r, eq, er);

    /* Quotient aliases numerator. */
    pbz_set(alias_n, pn);
    pbz_tdiv_qr(alias_n, r, alias_n, pd);
    snprintf(name, sizeof(name), "case%u_q_alias_n", index);
    check_result(name, alias_n, r, eq, er);

    /* Remainder aliases numerator. */
    pbz_set(alias_n, pn);
    pbz_tdiv_qr(q, alias_n, alias_n, pd);
    snprintf(name, sizeof(name), "case%u_r_alias_n", index);
    check_result(name, q, alias_n, eq, er);

    /* Quotient aliases divisor. */
    pbz_set(alias_d, pd);
    pbz_tdiv_qr(alias_d, r, pn, alias_d);
    snprintf(name, sizeof(name), "case%u_q_alias_d", index);
    check_result(name, alias_d, r, eq, er);

    /* Remainder aliases divisor. */
    pbz_set(alias_d, pd);
    pbz_tdiv_qr(q, alias_d, pn, alias_d);
    snprintf(name, sizeof(name), "case%u_r_alias_d", index);
    check_result(name, q, alias_d, eq, er);

    ok = 1;

cleanup:
    pbz_clears(pn, pd, q, r, alias_n, alias_d, alias_out,
               (pbz_ptr)NULL);
    mpz_clears(n, d, eq, er, NULL);
    gmp_randclear(state);
    return ok;
}

int main(void)
{
    static const struct {
        unsigned n;
        unsigned d;
    } sizes[] = {
        { 1, 1 },
        { 63, 31 },
        { 64, 64 },
        { 128, 65 },
        { 512, 256 },
        { 64 * 70, 64 * 70 },
        { 64 * 140, 64 * 70 },
        { 64 * 210, 64 * 141 },
        { 64 * 500, 64 * 200 }
    };

    unsigned index = 0;

    printf("PocketBignum signed integer division vs GMP\n");

    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        for (int sn = -1; sn <= 1; sn += 2) {
            for (int sd = -1; sd <= 1; sd += 2) {
                if (!check_case(sizes[i].n, sizes[i].d,
                                sn, sd, index++))
                    failures++;
            }
        }
    }

    printf("\nChecks: %u\nFailures: %u\n", checks, failures);
    return failures ? 1 : 0;
}

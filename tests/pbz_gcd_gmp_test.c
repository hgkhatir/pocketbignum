#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int load_pbn(pbz_ptr x, mpz_srcptr z) {
    char *s = mpz_get_str(NULL, 10, z);
    int rc;

    if (!s) {
        fprintf(stderr, "GMP string allocation failed\n");
        exit(2);
    }

    rc = pbz_set_str(x, s, 10);
    free(s);

    if (rc != 0) {
        fprintf(stderr, "PocketBignum input conversion failed\n");
        exit(2);
    }

    return 0;
}

static int compare_result(pbz_srcptr actual, mpz_srcptr expected,
                          const char *label) {
    size_t an = pbz_sizeinbase(actual, 10) + 3;
    size_t en = mpz_sizeinbase(expected, 10) + 3;
    size_t n = an > en ? an : en;
    char *as = malloc(n);
    char *es = malloc(n);
    int ok;

    if (!as || !es) {
        fprintf(stderr, "Test string allocation failed\n");
        exit(2);
    }

    pbz_get_str(as, 10, actual);
    mpz_get_str(es, 10, expected);

    ok = strcmp(as, es) == 0;

    if (!ok)
        fprintf(stderr, "FAIL %s: PocketBignum=%s GMP=%s\n",
                label, as, es);

    free(as);
    free(es);
    return ok;
}

static int check_case(pbz_ptr a, pbz_ptr b, pbz_ptr g,
                      mpz_srcptr za, mpz_srcptr zb,
                      mpz_ptr expected, const char *label) {
    load_pbn(a, za);
    load_pbn(b, zb);

    mpz_gcd(expected, za, zb);
    pbz_gcd(g, a, b);

    return compare_result(g, expected, label);
}

int main(void) {
    static const unsigned bits[][2] = {
        {1, 1}, {32, 16}, {64, 64}, {128, 96},
        {512, 256}, {1024, 1024},
        {2048, 1984}, {4096, 3072},
        {40 * 64, 39 * 64}, {64 * 64, 63 * 64},
        {256 * 64, 192 * 64}
    };

    gmp_randstate_t state;
    mpz_t za, zb, expected;
    pbz_t a, b, g;
    unsigned i, j;
    int checks = 0, failures = 0;

    gmp_randinit_mt(state);
    gmp_randseed_ui(state, 0x47434431UL);

    mpz_inits(za, zb, expected, NULL);
    pbz_init(a);
    pbz_init(b);
    pbz_init(g);

    /* Zero and small signed values. */
    for (long x = -20; x <= 20; ++x) {
        for (long y = -20; y <= 20; ++y) {
            mpz_set_si(za, x);
            mpz_set_si(zb, y);
            failures += !check_case(a, b, g, za, zb, expected, "small");
            ++checks;
        }
    }

    /* Random operands across sizes, including heap-workspace cases. */
    for (i = 0; i < sizeof(bits) / sizeof(bits[0]); ++i) {
        for (j = 0; j < 30; ++j) {
            mpz_urandomb(za, state, bits[i][0]);
            mpz_urandomb(zb, state, bits[i][1]);

            if (j & 1) mpz_neg(za, za);
            if (j & 2) mpz_neg(zb, zb);

            failures += !check_case(a, b, g, za, zb, expected,
                                    "random operands");
            ++checks;
        }
    }

    /* Output aliases the first input. */
    mpz_set_ui(za, 0);
    mpz_set_ui(zb, 0);
    mpz_setbit(za, 4095);
    mpz_setbit(zb, 3071);
    mpz_add_ui(za, za, 12345);
    mpz_add_ui(zb, zb, 6789);
    load_pbn(a, za);
    load_pbn(b, zb);
    mpz_gcd(expected, za, zb);
    pbz_gcd(a, a, b);
    failures += !compare_result(a, expected, "g aliases a");
    ++checks;

    /* Output aliases the second input. */
    load_pbn(a, za);
    load_pbn(b, zb);
    pbz_gcd(b, a, b);
    failures += !compare_result(b, expected, "g aliases b");
    ++checks;

    pbz_clear(a);
    pbz_clear(b);
    pbz_clear(g);
    mpz_clears(za, zb, expected, NULL);
    gmp_randclear(state);

    printf("PocketBignum GCD vs GMP\n");
    printf("Checks: %d\nFailures: %d\n", checks, failures);

    return failures ? 1 : 0;
}

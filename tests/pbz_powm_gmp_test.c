#include <gmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define CHECK_COUNT 240

static int failures;
static int checks;

static int set_from_mpz(pbz_ptr dst, mpz_srcptr src)
{
    size_t n = mpz_sizeinbase(src, 10) + 3;
    char *buf = malloc(n);
    int rc;

    if (!buf)
        return 0;

    mpz_get_str(buf, 10, src);
    rc = pbz_set_str(dst, buf, 10);
    free(buf);

    return rc == 0;
}

static int compare_with_mpz(pbz_srcptr actual, mpz_srcptr expected)
{
    size_t n = mpz_sizeinbase(expected, 10) + 3;
    char *a = malloc(n);
    char *b = malloc(n);
    int equal = 0;

    if (!a || !b)
        goto done;

    if (!pbz_get_str(a, 10, actual))
        goto done;

    mpz_get_str(b, 10, expected);
    equal = strcmp(a, b) == 0;

done:
    free(a);
    free(b);
    return equal;
}

static void make_modulus(
    mpz_ptr m,
    gmp_randstate_t rng,
    unsigned bits,
    int even)
{
    mpz_urandomb(m, rng, bits);
    mpz_setbit(m, bits - 1);

    if (even)
        mpz_clrbit(m, 0);
    else
        mpz_setbit(m, 0);

    if (mpz_cmp_ui(m, 2) <= 0)
        mpz_set_ui(m, even ? 4 : 3);
}

static int run_case(
    mpz_srcptr base,
    mpz_srcptr exponent,
    mpz_srcptr modulus,
    const char *description)
{
    pbz_t b, e, m, r;
    mpz_t expected;
    int ok = 0;

    pbz_init(b);
    pbz_init(e);
    pbz_init(m);
    pbz_init(r);
    mpz_init(expected);

    if (!set_from_mpz(b, base) ||
        !set_from_mpz(e, exponent) ||
        !set_from_mpz(m, modulus)) {
        fprintf(stderr, "Conversion failed: %s\n", description);
        goto done;
    }

    pbz_powm(r, b, e, m);
    mpz_powm(expected, base, exponent, modulus);

    checks++;
    ok = compare_with_mpz(r, expected);

    if (!ok) {
        char *bs = mpz_get_str(NULL, 10, base);
        char *es = mpz_get_str(NULL, 10, exponent);
        char *ms = mpz_get_str(NULL, 10, modulus);
        char *rs = malloc(mpz_sizeinbase(expected, 10) + 3);
        char *ps = malloc(mpz_sizeinbase(expected, 10) + 3);

        if (rs && ps) {
            pbz_get_str(rs, 10, r);
            mpz_get_str(ps, 10, expected);

            fprintf(stderr,
                "FAIL: %s\nbase=%s\nexp=%s\nmod=%s\n"
                "PocketBignum=%s\nGMP=%s\n",
                description, bs, es, ms, rs, ps);
        } else {
            fprintf(stderr, "FAIL: %s (result formatting failed)\n",
                    description);
        }

        free(bs);
        free(es);
        free(ms);
        free(rs);
        free(ps);
        failures++;
    }

done:
    mpz_clear(expected);
    pbz_clear(r);
    pbz_clear(m);
    pbz_clear(e);
    pbz_clear(b);
    return ok;
}

int main(void)
{
    gmp_randstate_t rng;
    mpz_t base, exponent, modulus;
    static const unsigned exponent_bits[] = {
        0, 1, 2, 7, 8, 36, 37, 140, 141, 450, 451, 600
    };

    gmp_randinit_mt(rng);
    gmp_randseed_ui(rng, 0x50424e);

    mpz_inits(base, exponent, modulus, NULL);

    for (int i = 0; i < CHECK_COUNT; i++) {
        unsigned mod_bits;
        unsigned exp_bits;
        int even;

        switch (i % 4) {
        case 0:
            /* One-limb odd modulus: small Montgomery path. */
            mod_bits = PBN_LIMB_BITS - 1;
            even = 0;
            break;
        case 1:
            /* Two-limb odd modulus: small Montgomery path. */
            mod_bits = PBN_LIMB_BITS + 1;
            even = 0;
            break;
        case 2:
            /* Three-limb odd modulus: general Montgomery path. */
            mod_bits = 2 * PBN_LIMB_BITS + 1;
            even = 0;
            break;
        default:
            /* Three-limb even modulus: general even-modulus path. */
            mod_bits = 2 * PBN_LIMB_BITS + 1;
            even = 1;
            break;
        }

        make_modulus(modulus, rng, mod_bits, even);

        /* Include negative and positive bases, with values larger than m. */
        mpz_urandomb(base, rng, 5 * PBN_LIMB_BITS + 13);
        if (i & 1)
            mpz_neg(base, base);

        exp_bits = exponent_bits[(unsigned)i %
            (sizeof(exponent_bits) / sizeof(exponent_bits[0]))];

        if (exp_bits == 0) {
            mpz_set_ui(exponent, 0);
        } else {
            mpz_urandomb(exponent, rng, exp_bits);
            mpz_setbit(exponent, exp_bits - 1);
        }

        char description[128];
        snprintf(description, sizeof(description),
                 "case %d: modulus_bits=%u exponent_bits=%u even=%d",
                 i, mod_bits, exp_bits, even);

        run_case(base, exponent, modulus, description);
    }

    /* Explicit negative base and large-base reduction cases. */
    mpz_set_str(base, "-123456789012345678901234567890123456789", 10);
    mpz_set_str(exponent, "123456789012345678901234567890123456789", 10);
    mpz_set_str(modulus, "18446744073709551629", 10);
    run_case(base, exponent, modulus, "explicit negative base / two-limb odd");

    mpz_set_str(base, "987654321098765432109876543210987654321", 10);
    mpz_set_str(exponent, "65537", 10);
    mpz_set_str(modulus,
        "340282366920938463463374607431768211507", 10);
    run_case(base, exponent, modulus, "explicit large base / general odd");

    printf("PocketBignum modular exponentiation vs GMP\n");
    printf("Checks: %d\n", checks);
    printf("Failures: %d\n", failures);

    mpz_clears(base, exponent, modulus, NULL);
    gmp_randclear(rng);

    return failures ? 1 : 0;
}

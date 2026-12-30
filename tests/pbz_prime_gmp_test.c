#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <stdlib.h>

static int check_value(pbz_ptr p, mpz_srcptr z, const char *label) {
    char *str = mpz_get_str(NULL, 10, z);
    int expected, actual, ok;

    if (!str) {
        fprintf(stderr, "GMP string allocation failed\n");
        exit(2);
    }

    if (pbz_set_str(p, str, 10) != 0) {
        fprintf(stderr, "PocketBignum conversion failed: %s\n", label);
        free(str);
        exit(2);
    }

    expected = mpz_probab_prime_p(z, 25);
    actual = pbz_probab_prime_p(p, 25);

    ok = ((expected == 0) == (actual == 0));

    if (!ok) {
        gmp_printf("FAIL %s: expected=%d actual=%d value=%Zd\n",
                   label, expected, actual, z);
    }

    free(str);
    return ok;
}

int main(void) {
    static const unsigned bits[] = {16, 32, 64, 128, 256, 512, 1024};
    gmp_randstate_t state;
    mpz_t z, prime;
    pbz_t p;
    unsigned i, j;
    int checks = 0, failures = 0;

    gmp_randinit_mt(state);
    gmp_randseed_ui(state, 0x50424e31UL);
    mpz_inits(z, prime, NULL);
    pbz_init(p);

    /* Small values: exercise table and ordinary primality paths. */
    for (unsigned long n = 0; n <= 2000; ++n) {
        mpz_set_ui(z, n);
        failures += !check_value(p, z, "small");
        ++checks;
    }

    for (i = 0; i < sizeof(bits) / sizeof(bits[0]); ++i) {
        for (j = 0; j < 20; ++j) {
            /* Generate a prime with the requested approximate bit length. */
            mpz_urandomb(z, state, bits[i]);
            mpz_setbit(z, bits[i] - 1);
            mpz_setbit(z, 0);
            mpz_nextprime(prime, z);

            failures += !check_value(p, prime, "generated prime");
            ++checks;

            /* Random odd candidates: prime or composite. */
            mpz_urandomb(z, state, bits[i]);
            mpz_setbit(z, bits[i] - 1);
            mpz_setbit(z, 0);

            failures += !check_value(p, z, "random odd");
            ++checks;
        }
    }

    pbz_clear(p);
    mpz_clears(z, prime, NULL);
    gmp_randclear(state);

    printf("PocketBignum primality vs GMP\n");
    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? 1 : 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gmp.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static unsigned checks;
static unsigned failures;

static int compare_value(pbz_srcptr actual, mpz_srcptr expected,
                         size_t bits, const char *label)
{
    size_t cap = bits * 30103 / 100000 + 32;
    char *a = malloc(cap);
    char *e = malloc(cap);
    int ok = 0;

    if (!a || !e) {
        fprintf(stderr, "Allocation failure in comparison\n");
        goto done;
    }

    if (!pbz_get_str(a, 10, actual) ||
        !mpz_get_str(e, 10, expected)) {
        fprintf(stderr, "String conversion failed: %s\n", label);
        goto done;
    }

    if (strcmp(a, e) != 0) {
        fprintf(stderr, "FAIL %s\nPocketBignum: %s\nGMP:          %s\n",
                label, a, e);
        goto done;
    }

    ok = 1;

done:
    free(a);
    free(e);
    checks++;
    if (!ok) failures++;
    return ok;
}

static int check_one(mpz_srcptr input, const char *label)
{
    pbz_t x, root, rem;
    mpz_t expected_root, expected_rem;
    size_t bits = mpz_sizeinbase(input, 2) + 2;
    int ok = 1;

    pbz_init(x);
    pbz_init(root);
    pbz_init(rem);
    mpz_inits(expected_root, expected_rem, NULL);

    char *input_str = mpz_get_str(NULL, 10, input);
    if (!input_str || pbz_set_str(x, input_str, 10) != 0) {
        fprintf(stderr, "Input conversion failed: %s\n", label);
        failures++;
        ok = 0;
        goto cleanup;
    }
    free(input_str);

    mpz_sqrtrem(expected_root, expected_rem, input);

    pbz_sqrtrem(root, rem, x);

    if (!compare_value(root, expected_root, bits, label))
        ok = 0;
    if (!compare_value(rem, expected_rem, bits, label))
        ok = 0;

    pbz_sqrt(root, x);
    if (!compare_value(root, expected_root, bits, "pbz_sqrt"))
        ok = 0;

cleanup:
    pbz_clear(x);
    pbz_clear(root);
    pbz_clear(rem);
    mpz_clears(expected_root, expected_rem, NULL);
    return ok;
}

static void check_aliases(mpz_srcptr input, const char *label)
{
    pbz_t x, root, rem;
    mpz_t expected_root, expected_rem;
    size_t bits = mpz_sizeinbase(input, 2) + 2;
    char alias_label[128];

    pbz_init(x);
    pbz_init(root);
    pbz_init(rem);
    mpz_inits(expected_root, expected_rem, NULL);

    char *input_str = mpz_get_str(NULL, 10, input);
    if (!input_str || pbz_set_str(x, input_str, 10) != 0) {
        fprintf(stderr, "Alias input conversion failed: %s\n", label);
        failures++;
        free(input_str);
        goto cleanup;
    }
    free(input_str);

    mpz_sqrtrem(expected_root, expected_rem, input);

    /* Root output aliases input. */
    pbz_sqrtrem(x, rem, x);
    snprintf(alias_label, sizeof(alias_label), "%s: s == x", label);
    compare_value(x, expected_root, bits, alias_label);
    compare_value(rem, expected_rem, bits, alias_label);

    /* Restore input, then remainder output aliases input. */
    input_str = mpz_get_str(NULL, 10, input);
    if (!input_str || pbz_set_str(x, input_str, 10) != 0) {
        fprintf(stderr, "Alias input restore failed: %s\n", label);
        failures++;
        free(input_str);
        goto cleanup;
    }
    free(input_str);

    pbz_sqrtrem(root, x, x);
    snprintf(alias_label, sizeof(alias_label), "%s: r == x", label);
    compare_value(root, expected_root, bits, alias_label);
    compare_value(x, expected_rem, bits, alias_label);

cleanup:
    pbz_clear(x);
    pbz_clear(root);
    pbz_clear(rem);
    mpz_clears(expected_root, expected_rem, NULL);
}

int main(void)
{
    static const unsigned long bit_sizes[] = {
        1, 2, 31, 32, 63, 64, 65, 127, 128, 129,
        255, 256, 257, 511, 512, 513, 1024, 2048,
        4096, 8192
    };

    gmp_randstate_t rng;
    mpz_t x, a, square;
    gmp_randinit_mt(rng);
    gmp_randseed_ui(rng, 0x5A17);

    mpz_inits(x, a, square, NULL);

    puts("PocketBignum integer square root vs GMP");

    for (size_t i = 0;
         i < sizeof(bit_sizes) / sizeof(bit_sizes[0]); ++i) {
        mpz_urandomb(x, rng, bit_sizes[i]);
        if (bit_sizes[i] > 1)
            mpz_setbit(x, bit_sizes[i] - 1);

        check_one(x, "random operand");
    }

    /* Test values immediately around perfect squares. */
    for (unsigned i = 0; i < 80; ++i) {
        unsigned long bits = 2 + (i * 127UL) % 2048UL;
        mpz_urandomb(a, rng, bits);
        mpz_add_ui(a, a, 1);
        mpz_mul(square, a, a);

        if (mpz_cmp_ui(square, 0) > 0) {
            mpz_sub_ui(x, square, 1);
            check_one(x, "square minus one");
        }

        check_one(square, "perfect square");

        mpz_add_ui(x, square, 1);
        check_one(x, "square plus one");
    }

    /* Explicitly exercise input/output aliasing on small and large inputs. */
    mpz_set_ui(x, 123456789);
    check_aliases(x, "single-limb alias");

    mpz_urandomb(x, rng, 4096);
    mpz_setbit(x, 4095);
    check_aliases(x, "large alias");

    mpz_clears(x, a, square, NULL);
    gmp_randclear(rng);

    printf("Checks: %u\nFailures: %u\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

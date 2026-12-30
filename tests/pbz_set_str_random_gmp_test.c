#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define CASES_PER_BASE 500
#define PBZ_TEST_PBZ_TEST_MAX_INPUT 256

static int failures;
static int checks;
static uint64_t rng_state = UINT64_C(0x9e3779b97f4a7c15);

static uint32_t random_u32(void) {
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return (uint32_t)((rng_state * UINT64_C(0x2545F4914F6CDD1D)) >> 32);
}

static unsigned random_range(unsigned n) {
    return n ? random_u32() % n : 0;
}

static char digit_char(unsigned d) {
    if (d < 10) return (char)('0' + d);
    if (d < 36) return (char)('A' + d - 10);
    return (char)('a' + d - 36);
}

static void make_valid(char *s, int base) {
    size_t n = 1 + random_range(160);
    size_t j = 0;
    size_t i;

    if (random_range(2))
        s[j++] = '-';

    for (i = 0; i < n; ++i) {
        s[j++] = digit_char(random_range((unsigned)base));

        /* GMP permits whitespace between digits. */
        if (i + 1 < n && random_range(8) == 0)
            s[j++] = ' ';
    }

    s[j] = '\0';
}

static void make_invalid(char *s) {
    static const char invalid[] = "+!@#$%^&*()_=[]{};:/?";
    static const char alphabet[] =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
        " \t+-!@#$%^&*()_=[]{};:/?";

    size_t n = 1 + random_range(160);
    size_t i;

    for (i = 0; i < n; ++i) {
        if (random_range(4) == 0)
            s[i] = invalid[random_range(sizeof(invalid) - 1)];
        else
            s[i] = alphabet[random_range(sizeof(alphabet) - 1)];
    }
    s[n] = '\0';
}

static void test_one(const char *s, int base) {
    pbz_t pbn;
    mpz_t gmp;
    char actual[1024];
    char expected[1024];
    int prc, grc;

    pbz_init(pbn);
    mpz_init(gmp);

    pbz_set_str(pbn, "9876543210123456789", 10);
    mpz_set_str(gmp, "9876543210123456789", 10);

    prc = pbz_set_str(pbn, s, base);
    grc = mpz_set_str(gmp, s, base);

    ++checks;

    if ((prc == 0) != (grc == 0)) {
        if (failures < 20)
            printf("FAIL return base=%d input=[%s] PBN=%d GMP=%d\n",
                   base, s, prc, grc);
        ++failures;
    } else if (prc == 0) {
        pbz_get_str(actual, 10, pbn);
        mpz_get_str(expected, 10, gmp);

        if (strcmp(actual, expected) != 0) {
            if (failures < 20)
                printf("FAIL value base=%d input=[%s]\n PBN=%s\n GMP=%s\n",
                       base, s, actual, expected);
            ++failures;
        }
    } else {
        pbz_get_str(actual, 10, pbn);
        if (strcmp(actual, "9876543210123456789") != 0) {
            if (failures < 20)
                printf("FAIL destination changed base=%d input=[%s]\n",
                       base, s);
            ++failures;
        }
    }

    mpz_clear(gmp);
    pbz_clear(pbn);
}

int main(void) {
    char input[PBZ_TEST_PBZ_TEST_MAX_INPUT];
    int base;
    int i;

    for (base = 2; base <= 62; ++base) {
        for (i = 0; i < CASES_PER_BASE; ++i) {
            if ((i & 1) == 0)
                make_valid(input, base);
            else
                make_invalid(input);

            test_one(input, base);
        }
    }

    printf("Random parser differential checks: %d\n", checks);
    printf("Failures: %d\n", failures);
    return failures ? 1 : 0;
}

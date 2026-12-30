#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <string.h>

static int failures;
static int checks;

static void test_case(const char *s, int base) {
    pbz_t pbn;
    mpz_t gmp;
    char actual[256], expected[256];
    int prc, grc;

    pbz_init(pbn);
    mpz_init(gmp);

    pbz_set_str(pbn, "9876543210123456789", 10);
    mpz_set_str(gmp, "9876543210123456789", 10);

    prc = pbz_set_str(pbn, s, base);
    grc = mpz_set_str(gmp, s, base);

    checks++;

    if ((prc == 0) != (grc == 0)) {
        printf("FAIL: return mismatch base=%d input=[%s] PBN=%d GMP=%d\n",
               base, s, prc, grc);
        failures++;
    } else if (prc == 0) {
        pbz_get_str(actual, 10, pbn);
        mpz_get_str(expected, 10, gmp);

        if (strcmp(actual, expected) != 0) {
            printf("FAIL: value mismatch base=%d input=[%s] PBN=%s GMP=%s\n",
                   base, s, actual, expected);
            failures++;
        }
    } else {
        /* Failed parsing must preserve the previous destination. */
        pbz_get_str(actual, 10, pbn);
        if (strcmp(actual, "9876543210123456789") != 0) {
            printf("FAIL: destination changed on error base=%d input=[%s]\n",
                   base, s);
            failures++;
        }
    }

    mpz_clear(gmp);
    pbz_clear(pbn);
}

int main(void) {
    static const struct {
        const char *s;
        int base;
    } cases[] = {
        {"0", 0}, {"00", 0}, {"0123", 0},
        {"0x123", 0}, {"0X123", 0},
        {"0b101", 0}, {"0B101", 0},
        {"0x", 0}, {"0b", 0},
        {"0x0", 0}, {"0b0", 0},
        {"0x123", 16}, {"0X123", 16},
        {"0b101", 2}, {"000123", 10},
        {"  123", 10}, {"123  ", 10},
        {"12 34", 10}, {"- 123", 10},
        {"+123", 10}, {"-0", 10},
        {"", 10}, {"   ", 10},
        {"0", 10}, {"000", 10},
        {"-000", 10}, {"  -00123  ", 10},
        {"0xFF", 0}, {"0b111111", 0},
        {"0XFF", 0}, {"0B111", 0},
        {"0xFF", 16}, {"0b11", 2}
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
        test_case(cases[i].s, cases[i].base);

    printf("Parser semantic checks: %d\n", checks);
    printf("Failures: %d\n", failures);
    return failures ? 1 : 0;
}

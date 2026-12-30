#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

static int checks, failures;

static void check_equal(const char *name, pbz_srcptr actual,
                        mpz_srcptr expected) {
    char a[256], e[256];

    pbz_get_str(a, 16, actual);
    mpz_get_str(e, 16, expected);

    ++checks;
    if (strcmp(a, e) != 0) {
        fprintf(stderr, "FAIL %s: actual=%s expected=%s\n",
                name, a, e);
        ++failures;
    }
}

static void check_same(const char *name, pbz_srcptr actual,
                       pbz_srcptr expected) {
    char a[256], e[256];

    pbz_get_str(a, 16, actual);
    pbz_get_str(e, 16, expected);

    ++checks;
    if (strcmp(a, e) != 0) {
        fprintf(stderr, "FAIL %s: actual=%s expected=%s\n",
                name, a, e);
        ++failures;
    }
}

static void test_manageable_shift(const char *value, unsigned long k) {
    pbz_t a, r, alias;
    mpz_t ma, mr;
    char name[128];

    pbz_inits(a, r, alias, NULL);
    mpz_inits(ma, mr, NULL);

    pbz_set_str(a, value, 10);
    mpz_set_str(ma, value, 10);

    pbz_fdiv_r_2exp(r, a, k);
    mpz_fdiv_r_2exp(mr, ma, k);
    snprintf(name, sizeof(name), "fdiv_r(%s,%lu)", value, k);
    check_equal(name, r, mr);

    pbz_set(alias, a);
    pbz_fdiv_r_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "fdiv_r alias(%s,%lu)", value, k);
    check_equal(name, alias, mr);

    pbz_cdiv_r_2exp(r, a, k);
    mpz_cdiv_r_2exp(mr, ma, k);
    snprintf(name, sizeof(name), "cdiv_r(%s,%lu)", value, k);
    check_equal(name, r, mr);

    pbz_set(alias, a);
    pbz_cdiv_r_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "cdiv_r alias(%s,%lu)", value, k);
    check_equal(name, alias, mr);

    pbz_clears(a, r, alias, NULL);
    mpz_clears(ma, mr, NULL);
}

static void test_huge_no_adjustment(void) {
    static const char *positive[] = {
        "0", "1", "123456789012345678901234567890"
    };
    static const char *negative[] = {
        "0", "-1", "-123456789012345678901234567890"
    };
    size_t i;

    for (i = 0; i < sizeof(positive) / sizeof(positive[0]); ++i) {
        pbz_t a, r, alias;

        pbz_inits(a, r, alias, NULL);
        pbz_set_str(a, positive[i], 10);

        pbz_fdiv_r_2exp(r, a, ULONG_MAX);
        check_same("huge positive fdiv remainder unchanged", r, a);

        pbz_set(alias, a);
        pbz_fdiv_r_2exp(alias, alias, ULONG_MAX);
        check_same("huge positive fdiv remainder alias", alias, a);

        pbz_clears(a, r, alias, NULL);
    }

    for (i = 0; i < sizeof(negative) / sizeof(negative[0]); ++i) {
        pbz_t a, r, alias;

        pbz_inits(a, r, alias, NULL);
        pbz_set_str(a, negative[i], 10);

        pbz_cdiv_r_2exp(r, a, ULONG_MAX);
        check_same("huge negative cdiv remainder unchanged", r, a);

        pbz_set(alias, a);
        pbz_cdiv_r_2exp(alias, alias, ULONG_MAX);
        check_same("huge negative cdiv remainder alias", alias, a);

        pbz_clears(a, r, alias, NULL);
    }
}
int main(void) {
    static const char *values[] = {
        "1", "-1", "5", "-5", "127", "-127",
        "18446744073709551615", "-18446744073709551615"
    };
    size_t i;

    /* hassan: Exercise exact limb boundaries and nearby shifts. */
    {
        static const unsigned long shifts[] = {
            1, PBN_B, 2 * PBN_B, 3 * PBN_B
        };

        for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
            size_t j;
            for (j = 0; j < sizeof(shifts) / sizeof(shifts[0]); ++j)
                test_manageable_shift(values[i], shifts[j]);
        }
    }

    test_huge_no_adjustment();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures != 0;
}

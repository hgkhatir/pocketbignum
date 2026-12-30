#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <gmp.h>
#include <stdio.h>
#include <string.h>

static int checks, failures;

static void check_equal(const char *name, pbz_srcptr actual,
                        mpz_srcptr expected) {
    char a[256], e[256];

    pbz_get_str(a, 16, actual);
    mpz_get_str(e, 16, expected);

    checks++;
    if (strcmp(a, e) != 0) {
        fprintf(stderr, "FAIL: %s: actual=%s expected=%s\n",
                name, a, e);
        failures++;
    }
}

static void test_case(const char *value, unsigned long k) {
    pbz_t a, q, r, alias;
    mpz_t ma, mq, mr;
    char name[128];

    pbz_inits(a, q, r, alias, NULL);
    mpz_inits(ma, mq, mr, NULL);

    pbz_set_str(a, value, 10);
    mpz_set_str(ma, value, 10);

    pbz_tdiv_q_2exp(q, a, k);
    mpz_tdiv_q_2exp(mq, ma, k);
    snprintf(name, sizeof(name), "tdiv_q(%s, %lu)", value, k);
    check_equal(name, q, mq);

    pbz_tdiv_r_2exp(r, a, k);
    mpz_tdiv_r_2exp(mr, ma, k);
    snprintf(name, sizeof(name), "tdiv_r(%s, %lu)", value, k);
    check_equal(name, r, mr);

    pbz_fdiv_q_2exp(q, a, k);
    mpz_fdiv_q_2exp(mq, ma, k);
    snprintf(name, sizeof(name), "fdiv_q(%s, %lu)", value, k);
    check_equal(name, q, mq);

    pbz_fdiv_r_2exp(r, a, k);
    mpz_fdiv_r_2exp(mr, ma, k);
    snprintf(name, sizeof(name), "fdiv_r(%s, %lu)", value, k);
    check_equal(name, r, mr);

    pbz_cdiv_q_2exp(q, a, k);
    mpz_cdiv_q_2exp(mq, ma, k);
    snprintf(name, sizeof(name), "cdiv_q(%s, %lu)", value, k);
    check_equal(name, q, mq);

    pbz_cdiv_r_2exp(r, a, k);
    mpz_cdiv_r_2exp(mr, ma, k);
    snprintf(name, sizeof(name), "cdiv_r(%s, %lu)", value, k);
    check_equal(name, r, mr);

    /* hassan: Verify in-place quotient and remainder for all rounding modes. */
    mpz_tdiv_q_2exp(mq, ma, k);
    pbz_set(alias, a);
    pbz_tdiv_q_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "tdiv_q alias(%s, %lu)", value, k);
    check_equal(name, alias, mq);

    mpz_tdiv_r_2exp(mr, ma, k);
    pbz_set(alias, a);
    pbz_tdiv_r_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "tdiv_r alias(%s, %lu)", value, k);
    check_equal(name, alias, mr);

    mpz_fdiv_q_2exp(mq, ma, k);
    pbz_set(alias, a);
    pbz_fdiv_q_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "fdiv_q alias(%s, %lu)", value, k);
    check_equal(name, alias, mq);

    mpz_fdiv_r_2exp(mr, ma, k);
    pbz_set(alias, a);
    pbz_fdiv_r_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "fdiv_r alias(%s, %lu)", value, k);
    check_equal(name, alias, mr);

    mpz_cdiv_q_2exp(mq, ma, k);
    pbz_set(alias, a);
    pbz_cdiv_q_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "cdiv_q alias(%s, %lu)", value, k);
    check_equal(name, alias, mq);

    mpz_cdiv_r_2exp(mr, ma, k);
    pbz_set(alias, a);
    pbz_cdiv_r_2exp(alias, alias, k);
    snprintf(name, sizeof(name), "cdiv_r alias(%s, %lu)", value, k);
    check_equal(name, alias, mr);

    pbz_set(alias, a);
    pbz_mul_2exp(alias, alias, k);
    mpz_mul_2exp(mq, ma, k);
    snprintf(name, sizeof(name), "mul_2exp alias(%s, %lu)", value, k);
    check_equal(name, alias, mq);

    pbz_clears(a, q, r, alias, NULL);
    mpz_clears(ma, mq, mr, NULL);
}

/* hassan: Exercise extreme shift counts without allocating huge remainders. */
static void test_extreme_quotients(void) {
    static const char *values[] = {
        "0", "1", "-1", "123456789012345678901234567890",
        "-123456789012345678901234567890"
    };
    static const unsigned long shifts[] = {
        ULONG_MAX, ULONG_MAX - 1, ULONG_MAX / 2
    };
    size_t i, j;
    int mode;

    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        pbz_t a, q, alias;
        mpz_t ma, mq;
        char name[160];

        pbz_inits(a, q, alias, NULL);
        mpz_inits(ma, mq, NULL);
        pbz_set_str(a, values[i], 10);
        mpz_set_str(ma, values[i], 10);

        for (j = 0; j < sizeof(shifts) / sizeof(shifts[0]); ++j) {
            for (mode = 0; mode < 3; ++mode) {
                if (mode == 0) {
                    pbz_tdiv_q_2exp(q, a, shifts[j]);
                    mpz_tdiv_q_2exp(mq, ma, shifts[j]);
                } else if (mode == 1) {
                    pbz_fdiv_q_2exp(q, a, shifts[j]);
                    mpz_fdiv_q_2exp(mq, ma, shifts[j]);
                } else {
                    pbz_cdiv_q_2exp(q, a, shifts[j]);
                    mpz_cdiv_q_2exp(mq, ma, shifts[j]);
                }

                snprintf(name, sizeof(name), "extreme quotient mode=%d value=%s shift=%lu",
                         mode, values[i], shifts[j]);
                check_equal(name, q, mq);

                pbz_set(alias, a);
                if (mode == 0)
                    pbz_tdiv_q_2exp(alias, alias, shifts[j]);
                else if (mode == 1)
                    pbz_fdiv_q_2exp(alias, alias, shifts[j]);
                else
                    pbz_cdiv_q_2exp(alias, alias, shifts[j]);

                snprintf(name, sizeof(name), "extreme quotient alias mode=%d value=%s shift=%lu",
                         mode, values[i], shifts[j]);
                check_equal(name, alias, mq);
            }
        }

        pbz_clears(a, q, alias, NULL);
        mpz_clears(ma, mq, NULL);
    }
}

int main(void) {
    static const char *values[] = {
        "0", "1", "-1", "2", "-2", "3", "-3",
        "127", "-127", "128", "-128",
        "18446744073709551615", "-18446744073709551615",
        "123456789012345678901234567890",
        "-123456789012345678901234567890"
    };
    static const unsigned long shifts[] = {
        0, 1, 2, 7, 8, 31, 32, 63, 64, 65, 127, 128, 255, 256, 511
    };
    size_t i, j;

    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
        for (j = 0; j < sizeof(shifts) / sizeof(shifts[0]); ++j)
            test_case(values[i], shifts[j]);

    test_extreme_quotients();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures != 0;
}

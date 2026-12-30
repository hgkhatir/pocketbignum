#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <limits.h>
#include <stdio.h>

static int sign_of(int x)
{
    return (x > 0) - (x < 0);
}

int main(void)
{
    static const char *values[] = {
        "0", "-0", "1", "-1", "1.5", "-1.5",
        "0.1", "-0.1", "9223372036854775807",
        "-9223372036854775808", "1e100", "-1e100"
    };
    static const long signed_values[] = {
        LONG_MIN, LONG_MIN + 1, -2, -1, 0, 1, 2,
        LONG_MAX - 1, LONG_MAX
    };
    static const unsigned long unsigned_values[] = {
        0UL, 1UL, 2UL, 3UL, ULONG_MAX - 1, ULONG_MAX
    };

    pbf_t x;
    mpfr_t mx;
    int failures = 0, checks = 0;

    pbf_init2(x, 256);
    mpfr_init2(mx, 256);

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if (pbf_set_str(x, values[i], 10, PBF_RNDN) ||
            mpfr_set_str(mx, values[i], 10, MPFR_RNDN)) {
            printf("PARSE FAILURE: %s\n", values[i]);
            failures++;
            continue;
        }

        for (size_t j = 0; j < sizeof(signed_values) / sizeof(signed_values[0]); ++j) {
            int p = sign_of(pbf_cmp_si(x, signed_values[j]));
            int m = sign_of(mpfr_cmp_si(mx, signed_values[j]));
            if (p != m) {
                printf("cmp_si mismatch: x=%s v=%ld PBF=%d MPFR=%d\n",
                       values[i], signed_values[j], p, m);
                failures++;
            }
            checks++;
        }

        for (size_t j = 0; j < sizeof(unsigned_values) / sizeof(unsigned_values[0]); ++j) {
            int p = sign_of(pbf_cmp_ui(x, unsigned_values[j]));
            int m = sign_of(mpfr_cmp_ui(mx, unsigned_values[j]));
            if (p != m) {
                printf("cmp_ui mismatch: x=%s v=%lu PBF=%d MPFR=%d\n",
                       values[i], unsigned_values[j], p, m);
                failures++;
            }
            checks++;
        }

        int psgn = pbf_sgn(x);
        int msgn = mpfr_sgn(mx);
        if (psgn != msgn) {
            printf("sgn mismatch: x=%s PBF=%d MPFR=%d\n",
                   values[i], psgn, msgn);
            failures++;
        }
        checks++;
    }

    pbf_set_inf(x, 1);
    mpfr_set_inf(mx, 1);
    for (size_t j = 0; j < sizeof(signed_values) / sizeof(signed_values[0]); ++j) {
        if (sign_of(pbf_cmp_si(x, signed_values[j])) !=
            sign_of(mpfr_cmp_si(mx, signed_values[j]))) failures++;
        checks++;
    }
    for (size_t j = 0; j < sizeof(unsigned_values) / sizeof(unsigned_values[0]); ++j) {
        if (sign_of(pbf_cmp_ui(x, unsigned_values[j])) !=
            sign_of(mpfr_cmp_ui(mx, unsigned_values[j]))) failures++;
        checks++;
    }
    if (pbf_sgn(x) != mpfr_sgn(mx)) failures++;
    checks++;

    pbf_set_inf(x, -1);
    mpfr_set_inf(mx, -1);
    for (size_t j = 0; j < sizeof(signed_values) / sizeof(signed_values[0]); ++j) {
        if (sign_of(pbf_cmp_si(x, signed_values[j])) !=
            sign_of(mpfr_cmp_si(mx, signed_values[j]))) failures++;
        checks++;
    }
    for (size_t j = 0; j < sizeof(unsigned_values) / sizeof(unsigned_values[0]); ++j) {
        if (sign_of(pbf_cmp_ui(x, unsigned_values[j])) !=
            sign_of(mpfr_cmp_ui(mx, unsigned_values[j]))) failures++;
        checks++;
    }
    if (pbf_sgn(x) != mpfr_sgn(mx)) failures++;
    checks++;

    pbf_set_nan(x);
    mpfr_set_nan(mx);
    for (size_t j = 0; j < sizeof(signed_values) / sizeof(signed_values[0]); ++j) {
        if (sign_of(pbf_cmp_si(x, signed_values[j])) !=
            sign_of(mpfr_cmp_si(mx, signed_values[j]))) failures++;
        checks++;
    }
    for (size_t j = 0; j < sizeof(unsigned_values) / sizeof(unsigned_values[0]); ++j) {
        if (sign_of(pbf_cmp_ui(x, unsigned_values[j])) !=
            sign_of(mpfr_cmp_ui(mx, unsigned_values[j]))) failures++;
        checks++;
    }
    if (pbf_sgn(x) != mpfr_sgn(mx)) failures++;
    checks++;

    pbf_clear(x);
    mpfr_clear(mx);

    printf("\nChecks: %d\nFailures: %d\n", checks, failures);
    return failures ? 1 : 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>

#include "../pocketbignum.h"
#include <gmp.h>

static unsigned long checks = 0;
static unsigned long failures = 0;

static void check_bit(const char *value, unsigned long k) {
    pbz_t p;
    mpz_t g;
    int actual, expected;

    pbz_init(p);
    mpz_init(g);

    if (pbz_set_str(p, value, 10) != 0 ||
        mpz_set_str(g, value, 10) != 0) {
        fprintf(stderr, "Input conversion failed: %s\n", value);
        failures++;
        goto done;
    }

    actual = pbz_tstbit(p, (pbn_bitcnt)k);
    expected = mpz_tstbit(g, (mp_bitcnt_t)k);
    checks++;

    if (actual != expected) {
        fprintf(stderr,
                "FAIL: value=%s bit=%lu PocketBignum=%d GMP=%d\n",
                value, k, actual, expected);
        failures++;
    }

done:
    pbz_clear(p);
    mpz_clear(g);
}

int main(void) {
    static const char *values[] = {
        "0", "1", "-1", "2", "-2", "3", "-3",
        "7", "-7", "8", "-8",
        "15", "-15", "16", "-16",
        "127", "-127", "128", "-128",
        "255", "-255", "256", "-256",
        "18446744073709551615",
        "-18446744073709551615",
        "18446744073709551616",
        "-18446744073709551616",
        "123456789012345678901234567890",
        "-123456789012345678901234567890"
    };

    static const unsigned long bits[] = {
        0, 1, 2, 3, 7, 8, 15, 16, 31, 32,
        33, 63, 64, 65, 66, 127, 128, 129,
        255, 256, 257, 511, 512, 513,
        1023, 1024, 1025
    };

    size_t i, j;

    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        for (j = 0; j < sizeof(bits) / sizeof(bits[0]); ++j)
            check_bit(values[i], bits[j]);

        check_bit(values[i], ULONG_MAX);
        check_bit(values[i], ULONG_MAX - 1);
        check_bit(values[i], ULONG_MAX / 2);
    }

    /* Exercise exact powers and their neighbors around limb boundaries. */
    for (i = 0; i <= 10; ++i) {
        unsigned long k = (unsigned long)i * sizeof(pbn_limb) * CHAR_BIT;

        if (k > 0) {
            char value[64];

            snprintf(value, sizeof(value), "1");
            check_bit(value, k - 1);
            check_bit(value, k);
            check_bit(value, k + 1);

            snprintf(value, sizeof(value), "-1");
            check_bit(value, k - 1);
            check_bit(value, k);
            check_bit(value, k + 1);
        }
    }

    printf("Checks: %lu\nFailures: %lu\n", checks, failures);
    return failures ? 1 : 0;
}

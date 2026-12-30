#include <gmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static uint64_t rng_state = UINT64_C(0x243f6a8885a308d3);
static unsigned long checks;
static unsigned long failures;

static uint64_t next_random(void)
{
    uint64_t x = rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    rng_state = x;
    return x * UINT64_C(0x2545F4914F6CDD1D);
}

static void random_bytes(uint8_t *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i)
        p[i] = (uint8_t)next_random();
}

static int check_case(unsigned precision, const char *label)
{
    uint8_t bytes[512];
    size_t byte_len = ((size_t)precision + 7u) / 8u;
    pbz_t actual;
    mpz_t expected;
    char actual_text[1100];
    char expected_text[1100];
    int ok;

    if (precision == 0 || precision > 4096 || byte_len > sizeof(bytes))
        return 0;

    random_bytes(bytes, byte_len);

    pbz_init(actual);
    mpz_init(expected);

    pbz_import(actual, byte_len, -1, 1, 0, 0, bytes);
    mpz_import(expected, byte_len, -1, 1, 0, 0, bytes);

    pbz_fdiv_r_2exp(actual, actual, precision);
    mpz_fdiv_r_2exp(expected, expected, precision);

    pbz_get_str(actual_text, 16, actual);
    mpz_get_str(expected_text, 16, expected);

    ok = strcmp(actual_text, expected_text) == 0;
    ++checks;

    if (!ok) {
        ++failures;
        fprintf(stderr,
                "FAIL %s precision=%u\n"
                "  PocketBignum: %s\n"
                "  GMP:          %s\n",
                label, precision, actual_text, expected_text);
    }

    pbz_clear(actual);
    mpz_clear(expected);
    return ok;
}

int main(void)
{
    static const unsigned boundaries[] = {
        1, 2, 7, 8, 9, 15, 16, 17,
        31, 32, 33, 63, 64, 65,
        127, 128, 129, 255, 256, 257,
        511, 512, 513, 1023, 1024, 1025,
        2047, 2048, 2049, 4095, 4096
    };

    size_t i;
    unsigned precision;

    for (i = 0; i < sizeof(boundaries) / sizeof(boundaries[0]); ++i)
        check_case(boundaries[i], "boundary");

    for (i = 0; i < 500; ++i) {
        precision = 1u + (unsigned)(next_random() % 4096u);
        check_case(precision, "random");
    }

    printf("\nChecks: %lu\nFailures: %lu\n", checks, failures);
    return failures ? 1 : 0;
}

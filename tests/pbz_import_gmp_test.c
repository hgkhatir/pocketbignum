#include <gmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#define PBZ_TEST_MAX_INPUT 2048
#define MAX_TEXT  4096

static uint64_t rng_state = UINT64_C(0x9e3779b97f4a7c15);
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

static void random_bytes(unsigned char *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i)
        p[i] = (unsigned char)next_random();
}

static int check_import(
    size_t count, size_t size, int order,
    int endian, size_t nails, const unsigned char *input,
    const char *label
)
{
    pbz_t actual;
    mpz_t expected;
    char actual_text[MAX_TEXT];
    char expected_text[MAX_TEXT];
    size_t bytes = count * size;
    int ok;

    (void)bytes;

    pbz_init(actual);
    mpz_init(expected);

    pbz_import(actual, count, order, size, endian, nails, input);
    mpz_import(expected, count, order, size, endian, nails, input);

    pbz_get_str(actual_text, 16, actual);
    mpz_get_str(expected_text, 16, expected);

    ok = strcmp(actual_text, expected_text) == 0;
    ++checks;

    if (!ok) {
        ++failures;
        fprintf(stderr,
                "FAIL %s: count=%zu size=%zu order=%d endian=%d nails=%zu\n"
                "  PocketBignum: %s\n"
                "  GMP:          %s\n",
                label, count, size, order, endian, nails,
                actual_text, expected_text);
    }

    pbz_clear(actual);
    mpz_clear(expected);
    return ok;
}

int main(void)
{
    static const size_t sizes[] = {1, 2, 3, 4, 8, 16};
    static const size_t counts[] = {1, 2, 3, 7, 16, 31};
    static const int orders[] = {-1, 1};
    static const int endians[] = {-1, 0, 1};

    unsigned char input[PBZ_TEST_MAX_INPUT];
    size_t si, ci, oi, ei, ni;
    unsigned long i;

    /* Matrix: word sizes, counts, orders, endianness, and nail counts. */
    for (si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
        size_t size = sizes[si];
        size_t nail_cases[] = {0, 1, 7, size * 4, size * 8 - 1};

        for (ci = 0; ci < sizeof(counts) / sizeof(counts[0]); ++ci) {
            size_t count = counts[ci];

            for (oi = 0; oi < sizeof(orders) / sizeof(orders[0]); ++oi) {
                for (ei = 0; ei < sizeof(endians) / sizeof(endians[0]); ++ei) {
                    for (ni = 0; ni < sizeof(nail_cases) / sizeof(nail_cases[0]); ++ni) {
                        size_t nails = nail_cases[ni];

                        if (nails >= size * 8)
                            continue;

                        random_bytes(input, count * size);

                        check_import(count, size, orders[oi],
                                     endians[ei], nails, input, "matrix");
                    }
                }
            }
        }
    }

    /* Zero count must produce zero, including with a NULL source. */
    {
        pbz_t actual;
        mpz_t expected;
        char a[MAX_TEXT], b[MAX_TEXT];

        pbz_init(actual);
        mpz_init(expected);
        pbz_set_ui(actual, 12345);
        mpz_set_ui(expected, 12345);

        pbz_import(actual, 0, -1, 1, 0, 0, NULL);
        mpz_import(expected, 0, -1, 1, 0, 0, NULL);

        pbz_get_str(a, 16, actual);
        mpz_get_str(b, 16, expected);

        ++checks;
        if (strcmp(a, b) != 0 || strcmp(a, "0") != 0) {
            ++failures;
            fprintf(stderr, "FAIL zero-count import: PBZ=%s GMP=%s\n", a, b);
        }

        pbz_clear(actual);
        mpz_clear(expected);
    }

    /* All-zero and high-nail-bit inputs. */
    memset(input, 0, sizeof(input));
    check_import(32, 4, -1, -1, 0, input, "all-zero");

    memset(input, 0xFF, sizeof(input));
    check_import(32, 3, 1, 1, 5, input, "nail-bits-set");

    /* Deterministic randomized coverage. */
    for (i = 0; i < 500; ++i) {
        size_t size = sizes[next_random() % (sizeof(sizes) / sizeof(sizes[0]))];
        size_t count = 1 + next_random() % 64;
        size_t nails = next_random() % (size * 8);
        int order = (next_random() & 1) ? 1 : -1;
        int endian = (int)(next_random() % 3) - 1;

        if (count * size > sizeof(input))
            continue;

        random_bytes(input, count * size);
        check_import(count, size, order, endian, nails, input, "random");
    }

    printf("\nChecks: %lu\nFailures: %lu\n", checks, failures);
    return failures ? 1 : 0;
}

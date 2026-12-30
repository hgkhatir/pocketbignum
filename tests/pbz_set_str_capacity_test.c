#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdint.h>
#include <limits.h>

static int failures = 0;
static int checks = 0;

#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { \
        failures++; \
        printf("FAIL: %s\n", msg); \
    } \
} while (0)

static void test_exact_base_capacity(void) {
    int lg;

    for (lg = 1; lg <= 5; lg++) {
        uintmax_t limb_limit = (uintmax_t)INT_MAX * PBN_B;
        uintmax_t bitcnt_limit =
            (uintmax_t)ULONG_MAX - ((uintmax_t)PBN_B - 1);
        uintmax_t max_bits =
            limb_limit < bitcnt_limit ? limb_limit : bitcnt_limit;
        uintmax_t max_digits = max_bits / (uintmax_t)lg;
        pbn_size limbs = -1;

        if (max_digits <= (uintmax_t)SIZE_MAX) {
            CHECK(pbn_set_str_exact_limbs_checked(
                      (size_t)max_digits, lg, &limbs),
                  "largest supported exact-base digit count accepted");

            CHECK(limbs > 0 && limbs <= INT_MAX,
                  "exact-base limb count fits metadata");

            if (max_digits < (uintmax_t)SIZE_MAX) {
                CHECK(!pbn_set_str_exact_limbs_checked(
                          (size_t)(max_digits + 1), lg, &limbs),
                      "one digit beyond exact-base limit rejected");
            }
        }
    }

    CHECK(!pbn_set_str_exact_limbs_checked(1, 0, &(pbn_size){0}),
          "zero bits per digit rejected");

    CHECK(!pbn_set_str_exact_limbs_checked(SIZE_MAX, 1, &(pbn_size){0}),
          "SIZE_MAX exact-base length rejected");
}

static void test_approximate_base_capacity(void) {
    pbn_size limbs = 0;

    CHECK(pbn_set_str_limbs_checked(10000, 10, &limbs),
          "ordinary decimal capacity accepted");
    CHECK(limbs > 0 && limbs <= INT_MAX,
          "ordinary decimal capacity is representable");

    CHECK(!pbn_set_str_limbs_checked(SIZE_MAX, 10, &limbs),
          "SIZE_MAX decimal length rejected");

    CHECK(!pbn_set_str_limbs_checked(100, 1, &limbs),
          "invalid base rejected");

    CHECK(!pbn_set_str_limbs_checked(100, 63, &limbs),
          "base above 62 rejected");
}

int main(void) {
    test_exact_base_capacity();
    test_approximate_base_capacity();

    printf("String capacity checks: %d\n", checks);
    printf("Failures: %d\n", failures);

    return failures ? 1 : 0;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <stdio.h>
#include <stdlib.h>

static int failures;

#define CHECK(c, msg) do { \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", msg); \
    } \
} while (0)

static void test_write(void)
{
    pbz_t x, expected;
    pbz_inits(x, expected, NULL);
    pbz_set_ui(x, 12345);

    pbn_limb *p = pbz_limbs_write(x, 2);
    p[0] = 0x1234;
    p[1] = 0x5678;
    pbz_limbs_finish(x, 2);

    pbz_set_ui(expected, 0x5678);
    pbz_mul_2exp(expected, expected, PBN_B);
    pbz_add_ui(expected, expected, 0x1234);
    CHECK(pbz_cmp(x, expected) == 0, "write positive");

    p = pbz_limbs_write(x, 2);
    p[0] = 7;
    p[1] = 0;
    pbz_limbs_finish(x, -1);

    pbz_set_si(expected, -7);
    CHECK(pbz_cmp(x, expected) == 0, "write negative");

    pbz_clears(x, expected, NULL);
}

static void test_modify(void)
{
    pbz_t x, expected;
    pbz_inits(x, expected, NULL);
    pbz_set_ui(x, 0x12345678UL);

    pbn_limb *p = pbz_limbs_modify(x, 2);
    CHECK(p[0] == 0x12345678UL, "modify preserves low limb");
    p[1] = 1;
    pbz_limbs_finish(x, 2);

    pbz_set_ui(expected, 1);
    pbz_mul_2exp(expected, expected, PBN_B);
    pbz_add_ui(expected, expected, 0x12345678UL);
    CHECK(pbz_cmp(x, expected) == 0, "modify extends value");

    pbz_clears(x, expected, NULL);
}

int main(void)
{
    test_write();
    test_modify();

    printf("Checks: 4\nFailures: %d\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

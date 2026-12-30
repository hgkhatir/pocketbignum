#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <stdio.h>
#include <stdlib.h>

static int failures;
static int checks;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", msg); \
    } \
} while (0)

static void test_modify_detaches(void)
{
    pbn_limb source[2] = { 0x1234, 0x5678 };
    pbz_t view, expected;

    pbz_init(expected);
    pbz_roinit_n(view, source, 2);

    pbn_limb *p = pbz_limbs_modify(view, 2);
    p[0] = 7;
    p[1] = 0;
    pbz_limbs_finish(view, 1);

    CHECK(source[0] == 0x1234 && source[1] == 0x5678,
          "modify must not change caller-owned source");
    CHECK(pbz_getlimbn(view, 0) == 7,
          "modified view has detached value");

    pbz_set_ui(expected, 7);
    CHECK(pbz_cmp(view, expected) == 0,
          "modified view compares correctly");

    pbz_clear(view);
    CHECK(source[0] == 0x1234 && source[1] == 0x5678,
          "clear must not free or modify caller-owned source");
    pbz_clear(expected);
}

static void test_write_detaches(void)
{
    pbn_limb source[2] = { 0x1234, 0x5678 };
    pbz_t view, expected;

    pbz_init(expected);
    pbz_roinit_n(view, source, 2);

    pbn_limb *p = pbz_limbs_write(view, 2);
    p[0] = 9;
    p[1] = 0;
    pbz_limbs_finish(view, 1);

    CHECK(source[0] == 0x1234 && source[1] == 0x5678,
          "write must not change caller-owned source");

    pbz_set_ui(expected, 9);
    CHECK(pbz_cmp(view, expected) == 0,
          "write view has detached value");

    pbz_clear(view);
    CHECK(source[0] == 0x1234 && source[1] == 0x5678,
          "clear after write must preserve caller buffer");
    pbz_clear(expected);
}

static void test_negative_view(void)
{
    pbn_limb source[2] = { 5, 0 };
    pbz_t view, expected;

    pbz_init(expected);
    pbz_roinit_n(view, source, -1);

    CHECK(pbz_sgn(view) == -1, "negative read-only view sign");
    pbz_neg(expected, view);
    CHECK(pbz_cmp_ui(expected, 5) == 0,
          "negative read-only view magnitude");

    pbz_clear(view);
    pbz_clear(expected);
}

int main(void)
{
    test_modify_detaches();
    test_write_detaches();
    test_negative_view();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

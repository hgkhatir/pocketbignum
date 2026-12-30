#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <stdio.h>
#include <stdlib.h>

static int checks, failures;

#define CHECK(c, msg) do { \
    ++checks; \
    if (!(c)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", msg); \
    } \
} while (0)

static void test_owned(void)
{
    pbz_t x;
    pbz_init(x);

    pbz_set_ui(x, 0x1234);
    const pbn_limb *p = pbz_limbs_read(x);

    CHECK(p == x->_mp_d, "read returns internal limb pointer");
    CHECK(p[0] == 0x1234, "read returns correct limb");

    pbz_set_ui(x, 0);
    CHECK(pbz_sgn(x) == 0, "read does not prevent later modification");

    pbz_clear(x);
}

static void test_readonly_view(void)
{
    pbn_limb source[2] = { 0x1234, 0x5678 };
    pbz_t x;
    pbz_init(x);
    pbz_roinit_n(x, source, 2);

    const pbn_limb *p = pbz_limbs_read(x);

    CHECK(p == source, "read returns borrowed source pointer");
    CHECK(p[0] == source[0] && p[1] == source[1],
          "read-only view exposes correct limbs");

    pbz_clear(x);
    CHECK(source[0] == 0x1234 && source[1] == 0x5678,
          "clear preserves borrowed storage");
}

static void test_zero(void)
{
    pbz_t x;
    pbz_init(x);

    const pbn_limb *p = pbz_limbs_read(x);
    CHECK(p != NULL, "zero integer has a valid limb pointer");

    pbz_clear(x);
}

int main(void)
{
    test_owned();
    test_readonly_view();
    test_zero();

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int checks, failures;

#define CHECK(cond, msg) do { \
    ++checks; \
    if (!(cond)) { \
        ++failures; \
        fprintf(stderr, "FAIL: %s\n", msg); \
    } \
} while (0)

static void check_value(pbz_srcptr x, const char *expected, const char *msg)
{
    char actual[256];
    pbz_get_str(actual, 10, x);
    CHECK(strcmp(actual, expected) == 0, msg);
}

int main(void)
{
    pbz_t x;
    unsigned char *source;

    pbz_init(x);

    /* Reuse a populated destination with a smaller import. */
    pbz_set_str(x, "123456789012345678901234567890", 10);
    {
        static const unsigned char data[] = {0x12, 0x34, 0x56, 0x78};
        pbz_import(x, sizeof(data), 1, 1, 1, 0, data);
        check_value(x, "305419896", "reuse populated destination");
    }

    /* Import directly from the destination's existing limb storage. */
    pbz_set_str(x, "1234605616436508552", 10);
    source = (unsigned char *)pbz_limbs_read(x);
    CHECK(source != NULL, "obtain source limbs");

    if (source != NULL) {
        pbz_import(x, 1, -1, sizeof(pbn_limb), -1, 0, source);
        check_value(x, sizeof(pbn_limb) == 8
                       ? "1234605616436508552"
                       : "1432778632",
                    "import from old destination limb storage");
    }

    /* Reuse again with zero count. */
    pbz_set_ui(x, 999);
    pbz_import(x, 0, -1, 1, 0, 0, NULL);
    check_value(x, "0", "zero-count import over populated destination");

    pbz_clear(x);

    printf("Checks: %d\nFailures: %d\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

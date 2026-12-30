#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    pbz_t z;
    char actual[32];

    pbz_init(z);
    pbz_set_str(z, "12345678901234567890", 10);

    pbz_import(z, 0, -1, 1, 0, 0, NULL);

    if (SIZ(z) != 0 || !pbz_get_str(actual, 10, z) ||
        strcmp(actual, "0") != 0) {
        fprintf(stderr, "FAIL: zero-count import did not set zero\n");
        pbz_clear(z);
        return 1;
    }

    pbz_clear(z);
    puts("PASS: zero-count import accepts NULL input and sets zero");
    return 0;
}

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *fail_alloc(size_t n) {
    (void)n;
    return NULL;
}

int main(void) {
    pbz_t x;
    void *(*old_alloc)(size_t);
    void *(*old_realloc)(void *, size_t, size_t);
    void (*old_free)(void *, size_t);

    char input[302];
    int old_size, old_alloc_size;
    pbn_limb *old_ptr;

    memset(input, '7', 300);
    input[300] = '\0';

    pbz_init(x);

    if (pbz_set_str(x, "123456789012345678901234567890", 10) != 0) {
        fprintf(stderr, "FAIL: could not initialize destination value\n");
        pbz_clear(x);
        return 1;
    }

    old_size = SIZ(x);
    old_alloc_size = ALLOC(x);
    old_ptr = PTR(x);

    pbn_get_memory_functions(&old_alloc, &old_realloc, &old_free);
    pbn_set_memory_functions(fail_alloc, old_realloc, old_free);

    int rc = pbz_set_str(x, input, 10);

    pbn_set_memory_functions(old_alloc, old_realloc, old_free);

    if (rc != -1) {
        fprintf(stderr, "FAIL: expected -1, got %d\n", rc);
        pbz_clear(x);
        return 1;
    }

    if (SIZ(x) != old_size ||
        ALLOC(x) != old_alloc_size ||
        PTR(x) != old_ptr) {
        fprintf(stderr, "FAIL: destination metadata changed\n");
        pbz_clear(x);
        return 1;
    }

    if (pbz_cmp_ui(x, 12345678901234567890UL) == 0) {
        /* This comparison is only meaningful if the value fits unsigned long. */
        puts("PASS: destination metadata preserved");
    }

    {
        char actual[64];

        if (!pbz_get_str(actual, 10, x)) {
            fprintf(stderr, "FAIL: could not convert destination\n");
            pbz_clear(x);
            return 1;
        }

        if (strcmp(actual, "123456789012345678901234567890") != 0) {
            fprintf(stderr, "FAIL: destination value changed: %s\n", actual);
            pbz_clear(x);
            return 1;
        }
    }

    pbz_clear(x);

    puts("PASS: digit-buffer allocation failure preserves destination");
    return 0;
}

#include <stdio.h>
#include <stdlib.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static unsigned allocation_count;

static void *counting_alloc(size_t n)
{
    allocation_count++;
    return malloc(n);
}

static void *counting_realloc(void *p, size_t old_n, size_t new_n)
{
    (void)old_n;
    return realloc(p, new_n);
}

static void counting_free(void *p, size_t n)
{
    (void)n;
    free(p);
}

int main(void)
{
    pbz_t a, b, g;

    pbz_init(a);
    pbz_init(b);
    pbz_init(g);

    /* Both operands have exactly 1000 limbs on a 64-bit limb build. */
    pbz_set_ui(a, 1);
    pbz_set_ui(b, 1);
    pbz_mul_2exp(a, a, 1000 * PBN_B - 1);
    pbz_mul_2exp(b, b, 1000 * PBN_B - 2);
    pbz_add_ui(a, a, 123);
    pbz_add_ui(b, b, 456);

    if (SIZ(a) < 1000 || SIZ(b) < 1000) {
        fprintf(stderr, "FAIL: HGCD threshold not reached: %d, %d\n",
                SIZ(a), SIZ(b));
        return EXIT_FAILURE;
    }

    allocation_count = 0;
    pbn_set_memory_functions(
        counting_alloc, counting_realloc, counting_free);

    pbz_gcd(g, a, b);

    pbn_set_memory_functions(NULL, NULL, NULL);

    printf("HGCD allocation count: %u\n", allocation_count);

    pbz_clears(a, b, g, (pbz_ptr)NULL);
    return EXIT_SUCCESS;
}

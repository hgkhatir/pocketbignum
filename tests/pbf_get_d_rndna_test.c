#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;

static uint64_t double_bits(double x) {
    uint64_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static void check(const char *name, pbf_srcptr x, uint64_t expected) {
    double actual = pbf_get_d(x, PBF_RNDNA);
    uint64_t got = double_bits(actual);

    if (got != expected) {
        printf("FAIL: %s: expected 0x%016llx, got 0x%016llx\n",
               name,
               (unsigned long long)expected,
               (unsigned long long)got);
        failures++;
    }
}

int main(void) {
    pbf_t x, delta;
    const unsigned long midpoint = (1UL << 53) + 1UL;

    /* Expected IEEE-754 binary64 bit patterns. */
    const uint64_t ONE       = UINT64_C(0x3ff0000000000000);
    const uint64_t NEXT_ONE  = UINT64_C(0x3ff0000000000001);
    const uint64_t NEG_ONE   = UINT64_C(0xbff0000000000000);
    const uint64_t NEG_NEXT  = UINT64_C(0xbff0000000000001);
    const uint64_t ZERO      = UINT64_C(0x0000000000000000);
    const uint64_t NEG_ZERO  = UINT64_C(0x8000000000000000);
    const uint64_t MIN_SUB   = UINT64_C(0x0000000000000001);
    const uint64_t NEG_MIN   = UINT64_C(0x8000000000000001);

    pbf_init2(x, 128);
    pbf_init2(delta, 128);

    /*
     * Normal midpoint:
     *   1 + 2^-53
     * halfway between 1.0 and the next binary64 number.
     */
    pbf_set_ui_2exp(x, midpoint, -53, PBF_RNDN);
    check("positive normal midpoint", x, NEXT_ONE);

    pbf_set_si_2exp(x, -(long)midpoint, -53, PBF_RNDN);
    check("negative normal midpoint", x, NEG_NEXT);

    /* A small exact perturbation: 2^-110. */
    pbf_set_ui_2exp(delta, 1, -110, PBF_RNDN);

    /* Just below and above the positive midpoint. */
    pbf_set_ui_2exp(x, midpoint, -53, PBF_RNDN);
    pbf_sub(x, x, delta, PBF_RNDN);
    check("positive normal below midpoint", x, ONE);

    pbf_set_ui_2exp(x, midpoint, -53, PBF_RNDN);
    pbf_add(x, x, delta, PBF_RNDN);
    check("positive normal above midpoint", x, NEXT_ONE);

    /* Just below and above the negative midpoint in magnitude. */
    pbf_set_si_2exp(x, -(long)midpoint, -53, PBF_RNDN);
    pbf_add(x, x, delta, PBF_RNDN);
    check("negative normal below midpoint", x, NEG_ONE);

    pbf_set_si_2exp(x, -(long)midpoint, -53, PBF_RNDN);
    pbf_sub(x, x, delta, PBF_RNDN);
    check("negative normal above midpoint", x, NEG_NEXT);

    /*
     * Subnormal midpoint:
     *   2^-1075
     * halfway between zero and the minimum positive subnormal.
     */
    pbf_set_ui_2exp(x, 1, -1075, PBF_RNDN);
    check("positive subnormal midpoint", x, MIN_SUB);

    pbf_set_si_2exp(x, -1, -1075, PBF_RNDN);
    check("negative subnormal midpoint", x, NEG_MIN);

    /* Perturbation smaller than the midpoint: 2^-1200. */
    pbf_set_ui_2exp(delta, 1, -1200, PBF_RNDN);

    pbf_set_ui_2exp(x, 1, -1075, PBF_RNDN);
    pbf_sub(x, x, delta, PBF_RNDN);
    check("positive subnormal below midpoint", x, ZERO);

    pbf_set_ui_2exp(x, 1, -1075, PBF_RNDN);
    pbf_add(x, x, delta, PBF_RNDN);
    check("positive subnormal above midpoint", x, MIN_SUB);

    pbf_set_si_2exp(x, -1, -1075, PBF_RNDN);
    pbf_add(x, x, delta, PBF_RNDN);
    check("negative subnormal below midpoint", x, NEG_ZERO);

    pbf_set_si_2exp(x, -1, -1075, PBF_RNDN);
    pbf_sub(x, x, delta, PBF_RNDN);
    check("negative subnormal above midpoint", x, NEG_MIN);

    pbf_clear(delta);
    pbf_clear(x);

    if (failures) {
        printf("pbf_get_d RNDNA: %d failure(s)\n", failures);
        return 1;
    }

    printf("pbf_get_d RNDNA: all tests passed\n");
    return 0;
}

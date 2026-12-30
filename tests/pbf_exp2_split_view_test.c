#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static unsigned long checks;
static unsigned long failures;

static void fail(const char *message)
{
    fprintf(stderr, "FAIL: %s\n", message);
    failures++;
}

static int same_fraction(pbf_view actual, pbf_view expected)
{
    return pbf_cmp_v(actual, expected) == 0;
}
static void check_value(
    unsigned long numerator,
    int negative,
    unsigned long denominator_shift,
    unsigned long expected_integer,
    unsigned long expected_fraction_numerator,
    unsigned long expected_fraction_shift
)
{
    pbf_t x, expected;
    pbf_view v, fraction, expected_view;
    unsigned long integer = ULONG_MAX;
    pbn_limb buffer[PBF_EXP2_MAX_LIMBS];
    int rc;

    pbf_init2(x, 256);
    pbf_init2(expected, 256);

    memset(buffer, 0, sizeof(buffer));

    checks++;

    rc = pbf_set_ui(x, numerator, PBF_RNDN);
    if (rc < 0)
        goto setup_failure;

    if (denominator_shift != 0) {
        rc = pbf_div_2ui(x, x, denominator_shift, PBF_RNDN);
        if (rc < 0)
            goto setup_failure;
    }

    if (negative) {
        rc = pbf_neg(x, x, PBF_RNDN);
        if (rc < 0)
            goto setup_failure;
    }

    rc = pbf_set_ui(expected, expected_fraction_numerator, PBF_RNDN);
    if (rc < 0)
        goto setup_failure;

    if (expected_fraction_shift != 0) {
        rc = pbf_div_2ui(
            expected, expected, expected_fraction_shift, PBF_RNDN
        );
        if (rc < 0)
            goto setup_failure;
    }

    v = pbf_view_of(x);
    expected_view = pbf_view_of(expected);

    rc = pbf_exp2_split_view(
        v, &integer, &fraction, buffer, PBF_EXP2_MAX_LIMBS
    );

    if (rc != 0) {
        fprintf(stderr, "FAIL decomposition: numerator=%lu negative=%d\n",
                numerator, negative);
        failures++;
        goto cleanup;
    }

    if (integer != expected_integer) {
        fprintf(stderr,
                "FAIL integer: expected=%lu actual=%lu\n",
                expected_integer, integer);
        failures++;
    }

    if (!same_fraction(fraction, expected_view)) {
        fprintf(stderr, "FAIL fractional value: numerator=%lu negative=%d\n",
                numerator, negative);
        failures++;
    }

    goto cleanup;

setup_failure:
    fprintf(stderr,
            "FAIL test setup: numerator=%lu negative=%d rc=%d\n",
            numerator, negative, rc);
    failures++;

cleanup:
    pbf_clear(expected);
    pbf_clear(x);
}

static void check_maximum_width(void)
{
    pbn_limb limbs[PBF_EXP2_MAX_LIMBS];
    pbn_limb buffer[PBF_EXP2_MAX_LIMBS];
    pbf_view v, fraction;
    unsigned long integer = 0;
    const unsigned long k = 4066;
    unsigned long expected_integer =
        1UL | (1UL << (4095 - 4066));
    pbn_size n = (PBF_EXP2_MAX_BITS + PBN_B - 1) / PBN_B;

    memset(limbs, 0, sizeof(limbs));
    memset(buffer, 0, sizeof(buffer));

    /* Construct a normalized 4096-bit significand.
       Its exponent is chosen so that v.ex == 30. */
    limbs[4095 / PBN_B] |=
        (pbn_limb)1 << (4095 % PBN_B);

    /* Integer bits begin at bit 4066. */
    limbs[k / PBN_B] |= (pbn_limb)1 << (k % PBN_B);

    /* Ensure the fractional part is nonzero. */
    limbs[0] |= 1;

    v.cls = PBF_C_NUM;
    v.sign = -1;
    v.mp = limbs;
    v.mn = n;
    v.e = 30 - PBF_EXP2_MAX_BITS;
    v.ex = 30;

    checks++;

    if (pbf_exp2_split_view(
            v, &integer, &fraction, buffer, PBF_EXP2_MAX_LIMBS) != 0) {
        fail("4096-bit significand should be accepted");
        return;
    }

    if (integer != expected_integer) {
        fail("4096-bit integer extraction");
    }

    if (fraction.cls != PBF_C_NUM ||
        fraction.sign != 1 ||
        fraction.e != v.e ||
        fraction.ex != v.e + 1 ||
        fraction.mn != 1 ||
        fraction.mp != buffer) {
        fail("4096-bit fractional view metadata");
        return;
    }

    if (buffer[0] != 1 ||
        pbn_bitlen_n(buffer, fraction.mn) != 1) {
        fail("4096-bit fractional mantissa");
    }
}

static void check_oversized_width(void)
{
    pbn_limb limbs[PBF_EXP2_MAX_LIMBS + 1];
    pbn_limb buffer[PBF_EXP2_MAX_LIMBS];
    pbf_view v, fraction;
    unsigned long integer = 123;
    pbn_size n = (4097 + PBN_B - 1) / PBN_B;

    memset(limbs, 0, sizeof(limbs));
    memset(buffer, 0, sizeof(buffer));

    limbs[4096 / PBN_B] |=
        (pbn_limb)1 << (4096 % PBN_B);

    v.cls = PBF_C_NUM;
    v.sign = 1;
    v.mp = limbs;
    v.mn = n;
    v.e = 30 - 4097;
    v.ex = 30;

    checks++;

    if (pbf_exp2_split_view(
            v, &integer, &fraction, buffer, PBF_EXP2_MAX_LIMBS) == 0) {
        fail("4097-bit significand should be rejected");
    }
}

static void check_invalid_top_limb(void)
{
    pbn_limb limbs[2] = { 1, 0 };
    pbn_limb buffer[PBF_EXP2_MAX_LIMBS];
    pbf_view v, fraction;
    unsigned long integer = 0;

    memset(buffer, 0, sizeof(buffer));

    v.cls = PBF_C_NUM;
    v.sign = 1;
    v.mp = limbs;
    v.mn = 2;
    v.e = -64;
    v.ex = 64;

    checks++;

    if (pbf_exp2_split_view(
            v, &integer, &fraction, buffer, PBF_EXP2_MAX_LIMBS) == 0) {
        fail("zero top limb should be rejected");
    }
}
static void check_insufficient_buffer(void)
{
    pbn_limb limbs[PBF_EXP2_MAX_LIMBS];
    pbn_limb buffer[1];
    pbf_view v, fraction;
    unsigned long integer = 0;
    pbn_size n = PBF_EXP2_MAX_LIMBS;

    memset(limbs, 0, sizeof(limbs));
    memset(buffer, 0, sizeof(buffer));

    /* A normalized 4096-bit significand with a nonzero low 128 bits. */
    limbs[n - 1] = (pbn_limb)1 << (PBN_B - 1);
    limbs[1] = 1;
    limbs[0] = 1;

    v.cls = PBF_C_NUM;
    v.sign = 1;
    v.mp = limbs;
    v.mn = n;
    v.e = 30 - PBF_EXP2_MAX_BITS;
    v.ex = 30;

    checks++;

    if (pbf_exp2_split_view(v, &integer, &fraction, buffer, 1) == 0)
        fail("insufficient buffer should be rejected");
}


static void check_long_min_exponent(void)
{
    pbn_limb limbs[1] = { 1 };
    pbn_limb buffer[PBF_EXP2_MAX_LIMBS];
    pbf_view v, fraction;
    unsigned long integer = 123;

    memset(buffer, 0, sizeof(buffer));

    v.cls = PBF_C_NUM;
    v.sign = 1;
    v.mp = limbs;
    v.mn = 1;
    v.e = LONG_MIN;
    v.ex = LONG_MIN + 1;

    checks++;

    if (pbf_exp2_split_view(
            v, &integer, &fraction, buffer, PBF_EXP2_MAX_LIMBS) != 0) {
        fail("LONG_MIN exponent should be handled");
        return;
    }

    if (integer != 0)
        fail("LONG_MIN exponent integer part should be zero");

    if (fraction.cls != PBF_C_NUM ||
        fraction.sign != 1 ||
        fraction.mp != limbs ||
        fraction.mn != 1 ||
        fraction.e != LONG_MIN ||
        fraction.ex != LONG_MIN + 1) {
        fail("LONG_MIN exponent fractional view");
    }
}

int main(void)
{
    check_value(5, 0, 0, 5, 0, 0);
    check_value(5, 1, 0, 5, 0, 0);

    check_value(13, 0, 2, 3, 1, 2);  /* 3.25 */
    check_value(13, 1, 2, 3, 1, 2);  /* -3.25 */

    check_value(1, 0, 2, 0, 1, 2);   /* 0.25 */
    check_value(1, 1, 2, 0, 1, 2);   /* -0.25 */

    check_value(3, 0, 1, 1, 1, 1);   /* 1.5 */
    check_value(3, 1, 1, 1, 1, 1);   /* -1.5 */

    check_value(1, 0, 3, 0, 1, 3);   /* 0.125 */
    check_value(1, 1, 3, 0, 1, 3);   /* -0.125 */

    check_maximum_width();
    check_oversized_width();
    check_invalid_top_limb();
    check_insufficient_buffer();
    check_long_min_exponent();

    printf("pbf_exp2_split_view: checks=%lu failures=%lu limbs=%d\n",
           checks, failures, PBN_LIMB_BITS);

    return failures ? 1 : 0;
}

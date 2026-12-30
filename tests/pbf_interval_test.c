#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define REF_PREC 2048

enum { OP_ADD, OP_SUB, OP_MUL, OP_DIV };

typedef struct {
    pbf_t lo;
    pbf_t hi;
} pbf_interval;

static unsigned comparisons, failures, printed;

static const char *op_name(int op)
{
    switch (op) {
        case OP_ADD: return "add";
        case OP_SUB: return "sub";
        case OP_MUL: return "mul";
        default:     return "div";
    }
}

/* Convert an MPFR value to PBF, preserving its exact binary value
   before rounding to the destination precision. */
static int mpfr_to_pbf(pbf_ptr dst, mpfr_srcptr src, pbf_rnd_t rnd)
{
    mpfr_exp_t e;
    char *s = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);
    if (!s) return -1;

    size_t n = strlen(s);
    if (s[0] == '-' || s[0] == '+')
        n--;

    size_t capacity = n + 48;
    char *input = malloc(capacity);
    if (!input) {
        mpfr_free_str(s);
        return -1;
    }

    snprintf(input, capacity, "%sp%ld", s, (long)e - (long)n);

    int ret = pbf_set_str(dst, input, 2, rnd);

    free(input);
    mpfr_free_str(s);
    return ret;
}

/* Convert a PBF value to MPFR exactly. */
static int pbf_to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e;
    char *s = pbf_get_str(NULL, &e, 2,
                          (size_t)pbf_get_prec(src),
                          src, PBF_RNDN);
    if (!s) return -1;

    int ret = mpfr_set_str(dst, s, 2, MPFR_RNDN);

    if (ret == 0) {
        size_t n = strlen(s);
        if (s[0] == '-' || s[0] == '+')
            n--;

        long shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(s);
    return ret;
}

static void interval_init(pbf_interval *x, pbf_prec_t prec)
{
    pbf_init2(x->lo, prec);
    pbf_init2(x->hi, prec);
}

static void interval_clear(pbf_interval *x)
{
    pbf_clear(x->lo);
    pbf_clear(x->hi);
}

/* Construct an outward-rounded interval from two MPFR values. */
static int interval_set_mpfr(pbf_interval *dst,
                             mpfr_srcptr lo, mpfr_srcptr hi)
{
    int a = mpfr_to_pbf(dst->lo, lo, PBF_RNDD);
    int b = mpfr_to_pbf(dst->hi, hi, PBF_RNDU);
    return (a == 0 && b == 0) ? 0 : -1;
}

static int interval_valid(pbf_interval *x)
{
    return pbf_cmp(x->lo, x->hi) <= 0;
}

/* One candidate operation, evaluated in both directions. */
static int candidate(pbf_ptr lo, pbf_ptr hi,
                     pbf_srcptr a, pbf_srcptr b, int op)
{
    int tl, th;

    switch (op) {
        case OP_ADD:
            tl = pbf_add(lo, a, b, PBF_RNDD);
            th = pbf_add(hi, a, b, PBF_RNDU);
            break;

        case OP_SUB:
            tl = pbf_sub(lo, a, b, PBF_RNDD);
            th = pbf_sub(hi, a, b, PBF_RNDU);
            break;

        case OP_MUL:
            tl = pbf_mul(lo, a, b, PBF_RNDD);
            th = pbf_mul(hi, a, b, PBF_RNDU);
            break;

        default:
            tl = pbf_div(lo, a, b, PBF_RNDD);
            th = pbf_div(hi, a, b, PBF_RNDU);
            break;
    }

    (void)tl;
    (void)th;
    return 0;
}

/* Compute the interval result using outward-rounded PBF operations. */
static int interval_operation(pbf_interval *r,
                              pbf_interval *a,
                              pbf_interval *b,
                              int op)
{
    if (op == OP_ADD) {
        pbf_add(r->lo, a->lo, b->lo, PBF_RNDD);
        pbf_add(r->hi, a->hi, b->hi, PBF_RNDU);
        return 0;
    }

    if (op == OP_SUB) {
        pbf_sub(r->lo, a->lo, b->hi, PBF_RNDD);
        pbf_sub(r->hi, a->hi, b->lo, PBF_RNDU);
        return 0;
    }

    if (op == OP_DIV &&
        pbf_cmp(b->lo, b->hi) <= 0) {
        /* Division is valid only when zero is outside the denominator. */
        if (pbf_sgn(b->lo) <= 0 && pbf_sgn(b->hi) >= 0)
            return -1;
    }

    pbf_prec_t prec = pbf_get_prec(r->lo);
    pbf_t candidate_lo, candidate_hi;
    pbf_init2(candidate_lo, prec);
    pbf_init2(candidate_hi, prec);

    pbf_srcptr aa[2] = {a->lo, a->hi};
    pbf_srcptr bb[2] = {b->lo, b->hi};

    int first = 1;

    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            candidate(candidate_lo, candidate_hi,
                      aa[i], bb[j], op);

            if (first) {
                pbf_set(r->lo, candidate_lo, PBF_RNDD);
                pbf_set(r->hi, candidate_hi, PBF_RNDU);
                first = 0;
            } else {
                if (pbf_cmp(candidate_lo, r->lo) < 0)
                    pbf_set(r->lo, candidate_lo, PBF_RNDD);

                if (pbf_cmp(candidate_hi, r->hi) > 0)
                    pbf_set(r->hi, candidate_hi, PBF_RNDU);
            }
        }
    }

    pbf_clear(candidate_hi);
    pbf_clear(candidate_lo);
    return 0;
}

/* MPFR reference: exact interval endpoint combinations,
   each evaluated with outward rounding. */
static int mpfr_reference(mpfr_ptr ref_lo, mpfr_ptr ref_hi,
                          mpfr_srcptr al, mpfr_srcptr ah,
                          mpfr_srcptr bl, mpfr_srcptr bh,
                          int op)
{
    if (op == OP_ADD) {
        mpfr_add(ref_lo, al, bl, MPFR_RNDD);
        mpfr_add(ref_hi, ah, bh, MPFR_RNDU);
        return 0;
    }

    if (op == OP_SUB) {
        mpfr_sub(ref_lo, al, bh, MPFR_RNDD);
        mpfr_sub(ref_hi, ah, bl, MPFR_RNDU);
        return 0;
    }

    if (op == OP_DIV &&
        mpfr_sgn(bl) <= 0 && mpfr_sgn(bh) >= 0)
        return -1;

    mpfr_t l, h;
    mpfr_init2(l, REF_PREC);
    mpfr_init2(h, REF_PREC);

    mpfr_srcptr aa[2] = {al, ah};
    mpfr_srcptr bb[2] = {bl, bh};

    int first = 1;

    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            if (op == OP_MUL) {
                mpfr_mul(l, aa[i], bb[j], MPFR_RNDD);
                mpfr_mul(h, aa[i], bb[j], MPFR_RNDU);
            } else {
                mpfr_div(l, aa[i], bb[j], MPFR_RNDD);
                mpfr_div(h, aa[i], bb[j], MPFR_RNDU);
            }

            if (first) {
                mpfr_set(ref_lo, l, MPFR_RNDD);
                mpfr_set(ref_hi, h, MPFR_RNDU);
                first = 0;
            } else {
                if (mpfr_cmp(l, ref_lo) < 0)
                    mpfr_set(ref_lo, l, MPFR_RNDD);

                if (mpfr_cmp(h, ref_hi) > 0)
                    mpfr_set(ref_hi, h, MPFR_RNDU);
            }
        }
    }

    mpfr_clear(h);
    mpfr_clear(l);
    return 0;
}

static int check_one(int op, pbf_interval *a, pbf_interval *b,
                     unsigned index, pbf_prec_t prec)
{
    pbf_interval result;
    interval_init(&result, prec);

    mpfr_t al, ah, bl, bh, ref_lo, ref_hi, actual_lo, actual_hi;

    mpfr_init2(al, REF_PREC);
    mpfr_init2(ah, REF_PREC);
    mpfr_init2(bl, REF_PREC);
    mpfr_init2(bh, REF_PREC);
    mpfr_init2(ref_lo, REF_PREC);
    mpfr_init2(ref_hi, REF_PREC);
    mpfr_init2(actual_lo, REF_PREC);
    mpfr_init2(actual_hi, REF_PREC);

    int failed = 0;

    if (pbf_to_mpfr(al, a->lo) || pbf_to_mpfr(ah, a->hi) ||
        pbf_to_mpfr(bl, b->lo) || pbf_to_mpfr(bh, b->hi))
        goto cleanup;

    if (mpfr_reference(ref_lo, ref_hi, al, ah, bl, bh, op) != 0)
        goto cleanup;

    if (interval_operation(&result, a, b, op) != 0)
        goto cleanup;

    if (pbf_to_mpfr(actual_lo, result.lo) ||
        pbf_to_mpfr(actual_hi, result.hi))
        goto cleanup;

    comparisons++;

    /* The PBF interval must contain the MPFR reference interval. */
    int lower_ok = mpfr_cmp(actual_lo, ref_lo) <= 0;
    int upper_ok = mpfr_cmp(actual_hi, ref_hi) >= 0;

    if (!lower_ok || !upper_ok || !interval_valid(&result)) {
        failed = 1;
        failures++;

        if (printed++ < 30) {
            printf("FAIL op=%s case=%u precision=%ld "
                   "lower_ok=%d upper_ok=%d valid=%d\n",
                   op_name(op), index, (long)prec,
                   lower_ok, upper_ok, interval_valid(&result));
        }
    }

cleanup:
    mpfr_clear(actual_hi);
    mpfr_clear(actual_lo);
    mpfr_clear(ref_hi);
    mpfr_clear(ref_lo);
    mpfr_clear(bh);
    mpfr_clear(bl);
    mpfr_clear(ah);
    mpfr_clear(al);
    interval_clear(&result);

    return failed;
}

static unsigned rng_state = 0x7a31c9e5u;

static uint32_t random_u32(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void run_case(const char *al_s, const char *ah_s,
                     const char *bl_s, const char *bh_s,
                     unsigned index)
{
    static const pbf_prec_t precisions[] = {
        1, 2, 53, 128, 256, 512
    };

    mpfr_t al, ah, bl, bh;
    mpfr_init2(al, REF_PREC);
    mpfr_init2(ah, REF_PREC);
    mpfr_init2(bl, REF_PREC);
    mpfr_init2(bh, REF_PREC);

    if (mpfr_set_str(al, al_s, 10, MPFR_RNDN) ||
        mpfr_set_str(ah, ah_s, 10, MPFR_RNDN) ||
        mpfr_set_str(bl, bl_s, 10, MPFR_RNDN) ||
        mpfr_set_str(bh, bh_s, 10, MPFR_RNDN)) {
        failures++;
        goto done;
    }

    for (size_t k = 0; k < sizeof(precisions)/sizeof(precisions[0]); k++) {
        pbf_prec_t prec = precisions[k];
        pbf_interval a, b;

        interval_init(&a, prec);
        interval_init(&b, prec);

        if (interval_set_mpfr(&a, al, ah) ||
            interval_set_mpfr(&b, bl, bh) ||
            !interval_valid(&a) || !interval_valid(&b)) {
            failures++;
            interval_clear(&b);
            interval_clear(&a);
            continue;
        }

        for (int op = OP_ADD; op <= OP_DIV; op++) {
            check_one(op, &a, &b, index, prec);
        }

        interval_clear(&b);
        interval_clear(&a);
    }

done:
    mpfr_clear(bh);
    mpfr_clear(bl);
    mpfr_clear(ah);
    mpfr_clear(al);
}

int main(void)
{
    static const char *cases[][4] = {
        {"1", "2", "3", "4"},
        {"-4", "-2", "1", "3"},
        {"1", "3", "-5", "-2"},
        {"-3", "-1", "-5", "-2"},
        {"-2", "3", "4", "7"},
        {"-8", "-3", "-4", "2"},
        {"0.125", "0.5", "2", "8"},
        {"-0.5", "0.5", "2", "4"},
        {"10", "100", "-0.25", "-0.125"},
        {"-100", "-10", "0.125", "0.25"},
        {"1e-100", "2e-100", "1e100", "2e100"},
        {"-1e-100", "1e-100", "1e100", "2e100"},
        {"1.25", "1.5", "0.75", "0.875"},
        {"-1.5", "-1.25", "-0.875", "-0.75"},
        {"-10", "10", "-20", "20"}
    };

    printf("===== REPRESENTATIVE INTERVALS =====\n");

    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
        run_case(cases[i][0], cases[i][1],
                 cases[i][2], cases[i][3], i);
    }

    printf("\n===== RANDOM INTERVALS =====\n");

    for (unsigned i = 0; i < 500; i++) {
        /* Generate ordered integer intervals. Keep the denominator
           away from zero so division is always defined. */
        int32_t x1 = (int32_t)(random_u32() % 20001) - 10000;
        int32_t x2 = (int32_t)(random_u32() % 20001) - 10000;
        int32_t y1 = (int32_t)(random_u32() % 20001) - 10000;
        int32_t y2 = (int32_t)(random_u32() % 20001) - 10000;

        if (x1 > x2) { int32_t t = x1; x1 = x2; x2 = t; }
        if (y1 > y2) { int32_t t = y1; y1 = y2; y2 = t; }

        if (y1 <= 0 && y2 >= 0) {
            if (y1 < 0)
                y1 = -10001;
            else
                y2 = 10001;
        }

        char a[32], b[32], c[32], d[32];

        snprintf(a, sizeof(a), "%d", x1);
        snprintf(b, sizeof(b), "%d", x2);
        snprintf(c, sizeof(c), "%d", y1);
        snprintf(d, sizeof(d), "%d", y2);

        run_case(a, b, c, d, 1000 + i);
    }

    printf("\n===== SUMMARY =====\n");
    printf("Comparisons: %u\n", comparisons);
    printf("Failures:    %u\n", failures);

    pbf_free_cache();
    return failures ? 1 : 0;
}

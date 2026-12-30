#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    mpfr_rnd_t mr;
    pbf_rnd_t pr;
} pbf_test_rounding_mode_t;

static const pbf_test_rounding_mode_t modes[] = {
    {"RNDN", MPFR_RNDN, PBF_RNDN},
    {"RNDZ", MPFR_RNDZ, PBF_RNDZ},
    {"RNDU", MPFR_RNDU, PBF_RNDU},
    {"RNDD", MPFR_RNDD, PBF_RNDD}
};

enum { ADD, MUL, DIV };

static unsigned failures, comparisons, printed;

static int to_mpfr(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;
    char *s = pbf_get_str(NULL, &e, 2,
                          (size_t)pbf_get_prec(src),
                          src, PBF_RNDN);
    if (!s) return -1;

    int ret = mpfr_set_str(dst, s, 2, MPFR_RNDN);

    if (ret == 0) {
        size_t n = strlen(s);
        if (s[0] == '-' || s[0] == '+') n--;
        long shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(s);
    return ret;
}

static int calculate_pbf(int op, pbf_ptr r,
                         pbf_srcptr a, pbf_srcptr b, pbf_rnd_t rnd)
{
    if (op == ADD) return pbf_add(r, a, b, rnd);
    if (op == MUL) return pbf_mul(r, a, b, rnd);
    return pbf_div(r, a, b, rnd);
}

static int calculate_mpfr(int op, mpfr_ptr r,
                          mpfr_srcptr a, mpfr_srcptr b, mpfr_rnd_t rnd)
{
    if (op == ADD) return mpfr_add(r, a, b, rnd);
    if (op == MUL) return mpfr_mul(r, a, b, rnd);
    return mpfr_div(r, a, b, rnd);
}

static const char *op_name(int op)
{
    return op == ADD ? "add" : op == MUL ? "mul" : "div";
}

/*
 * side=0: destination aliases left operand.
 * side=1: destination aliases right operand.
 */
static void check_alias(int op, pbf_srcptr a, pbf_srcptr b,
                        unsigned index, int side)
{
    pbf_prec_t precision = pbf_get_prec(a);

    pbf_t work;
    mpfr_t ma, mb, expected, actual;

    pbf_init2(work, precision);
    mpfr_init2(ma, 1024);
    mpfr_init2(mb, 1024);
    mpfr_init2(expected, (mpfr_prec_t)precision);
    mpfr_init2(actual, 1024);

    if (to_mpfr(ma, a) || to_mpfr(mb, b)) {
        failures++;
        goto cleanup;
    }

    for (size_t i = 0; i < sizeof(modes)/sizeof(modes[0]); i++) {
        const pbf_test_rounding_mode_t *m = &modes[i];

        /* Restore the exact original aliased operand for every mode. */
        if (pbf_set(work, side ? b : a, PBF_RNDN) != 0) {
            failures++;
            continue;
        }

        int mt = calculate_mpfr(op, expected, ma, mb, m->mr);

        int pt = side
            ? calculate_pbf(op, work, a, work, m->pr)
            : calculate_pbf(op, work, work, b, m->pr);

        int conversion = to_mpfr(actual, work);
        int equal = conversion == 0 && mpfr_equal_p(expected, actual);

        comparisons++;

        if (!equal || pt != mt) {
            failures++;
            if (printed++ < 30) {
                printf("FAIL op=%s side=%s case=%u precision=%ld "
                       "mode=%s ternary(PBF=%d MPFR=%d) equal=%d\n",
                       op_name(op), side ? "right" : "left",
                       index, (long)precision, m->name, pt, mt, equal);
            }
        }
    }

cleanup:
    mpfr_clear(actual);
    mpfr_clear(expected);
    mpfr_clear(mb);
    mpfr_clear(ma);
    pbf_clear(work);
}

static void run_pair(mpfr_srcptr a, mpfr_srcptr b, unsigned index)
{
    static const pbf_prec_t precisions[] = {1, 2, 53, 128, 256, 512};

    for (size_t i = 0; i < sizeof(precisions)/sizeof(precisions[0]); i++) {
        pbf_t pa, pb;
        pbf_prec_t p = precisions[i];

        pbf_init2(pa, p);
        pbf_init2(pb, p);

        /* Inputs are first rounded to the target PBF precision. */
        mpfr_t ta, tb;
        mpfr_init2(ta, (mpfr_prec_t)p);
        mpfr_init2(tb, (mpfr_prec_t)p);
        mpfr_set(ta, a, MPFR_RNDN);
        mpfr_set(tb, b, MPFR_RNDN);

        char *sa = mpfr_get_str(NULL, &(mpfr_exp_t){0}, 2, 0, ta, MPFR_RNDN);
        char *sb = mpfr_get_str(NULL, &(mpfr_exp_t){0}, 2, 0, tb, MPFR_RNDN);

        if (!sa || !sb) {
            failures++;
            if (sa) mpfr_free_str(sa);
            if (sb) mpfr_free_str(sb);
            mpfr_clear(tb);
            mpfr_clear(ta);
            pbf_clear(pb);
            pbf_clear(pa);
            continue;
        }

        /* Exact binary conversion using the existing MPFR/PBF string path. */
        mpfr_exp_t ea, eb;
        mpfr_free_str(sa);
        mpfr_free_str(sb);
        sa = mpfr_get_str(NULL, &ea, 2, 0, ta, MPFR_RNDN);
        sb = mpfr_get_str(NULL, &eb, 2, 0, tb, MPFR_RNDN);

        size_t na = strlen(sa), nb = strlen(sb);
        if (sa[0] == '-' || sa[0] == '+') na--;
        if (sb[0] == '-' || sb[0] == '+') nb--;

        char *xa = malloc(na + 40);
        char *xb = malloc(nb + 40);

        if (!xa || !xb) {
            failures++;
        } else {
            snprintf(xa, na + 40, "%sp%ld", sa, (long)ea - (long)na);
            snprintf(xb, nb + 40, "%sp%ld", sb, (long)eb - (long)nb);

            if (pbf_set_str(pa, xa, 2, PBF_RNDN) ||
                pbf_set_str(pb, xb, 2, PBF_RNDN)) {
                failures++;
            } else {
                for (int op = ADD; op <= DIV; op++) {
                    if (op == DIV && mpfr_zero_p(tb)) continue;
                    check_alias(op, pa, pb, index, 0);
                    check_alias(op, pa, pb, index, 1);
                }
            }
        }

        free(xa);
        free(xb);
        mpfr_free_str(sa);
        mpfr_free_str(sb);
        mpfr_clear(tb);
        mpfr_clear(ta);
        pbf_clear(pb);
        pbf_clear(pa);
    }
}

int main(void)
{
    static const char *values[][2] = {
        {"1", "2"}, {"-1", "2"}, {"1", "-2"},
        {"-1", "-2"}, {"1.5", "0.5"},
        {"0.125", "-0.125"}, {"100", "-99"},
        {"1e-100", "1e100"}, {"-1e-100", "1e100"}
    };

    mpfr_t a, b;
    mpfr_init2(a, 384);
    mpfr_init2(b, 384);

    printf("===== REPRESENTATIVE INPUTS =====\n");

    for (unsigned i = 0; i < sizeof(values)/sizeof(values[0]); i++) {
        mpfr_set_str(a, values[i][0], 10, MPFR_RNDN);
        mpfr_set_str(b, values[i][1], 10, MPFR_RNDN);
        run_pair(a, b, i);
    }

    printf("\n===== SUMMARY =====\n");
    printf("Comparisons: %u\n", comparisons);
    printf("Failures:    %u\n", failures);

    mpfr_clear(b);
    mpfr_clear(a);
    pbf_free_cache();

    return failures ? 1 : 0;
}

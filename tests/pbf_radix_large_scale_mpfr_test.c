#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"
#include <mpfr.h>
#include <stdio.h>
#include <string.h>

static int check_large_scale_parse(void)
{
    pbf_t px;
    mpfr_t mx;
    pbf_exp_t pe = 0;
    mpfr_exp_t me = 0;
    char *ps = NULL, *ms = NULL;
    int pr, mr, failed = 0;

    pbf_init2(px, 256);
    mpfr_init2(mx, 256);

    pr = pbf_set_str(px, "1e7000", 10, PBF_RNDN);
    mr = mpfr_set_str(mx, "1e7000", 10, MPFR_RNDN);

    if (pr != 0 || mr != 0) {
        printf("PARSE: status mismatch (PBF=%d, MPFR=%d)\n", pr, mr);
        failed = 1;
        goto done;
    }

    /* Binary export compares the parsed values without radix scaling. */
    ps = pbf_get_str(NULL, &pe, 2, 256, px, PBF_RNDN);
    ms = mpfr_get_str(NULL, &me, 2, 256, mx, MPFR_RNDN);

    if (!ps || !ms) {
        printf("PARSE: export allocation failure\n");
        failed = 1;
    } else if (pe != (pbf_exp_t)me || strcmp(ps, ms) != 0) {
        printf("PARSE: value mismatch\n");
        printf("  PBF : %s @ %ld\n", ps, (long)pe);
        printf("  MPFR: %s @ %ld\n", ms, (long)me);
        failed = 1;
    } else {
        printf("PASS: large-scale decimal parsing (1e7000)\n");
    }

done:
    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);
    mpfr_clear(mx);
    pbf_clear(px);
    return failed;
}


static int check_large_scale_parse_negative(void)
{
    pbf_t px;
    mpfr_t mx;
    pbf_exp_t pe = 0;
    mpfr_exp_t me = 0;
    char *ps = NULL, *ms = NULL;
    int pr, mr, failed = 0;

    pbf_init2(px, 256);
    mpfr_init2(mx, 256);

    pr = pbf_set_str(px, "-1e-7000", 10, PBF_RNDN);
    mr = mpfr_set_str(mx, "-1e-7000", 10, MPFR_RNDN);

    if (pr != 0 || mr != 0) {
        printf("PARSE: status mismatch (PBF=%d, MPFR=%d)\n", pr, mr);
        failed = 1;
        goto done;
    }

    /* Binary export compares the parsed values without radix scaling. */
    ps = pbf_get_str(NULL, &pe, 2, 256, px, PBF_RNDN);
    ms = mpfr_get_str(NULL, &me, 2, 256, mx, MPFR_RNDN);

    if (!ps || !ms) {
        printf("PARSE: export allocation failure\n");
        failed = 1;
    } else if (pe != (pbf_exp_t)me || strcmp(ps, ms) != 0) {
        printf("PARSE: value mismatch\n");
        printf("  PBF : %s @ %ld\n", ps, (long)pe);
        printf("  MPFR: %s @ %ld\n", ms, (long)me);
        failed = 1;
    } else {
        printf("PASS: large-scale decimal parsing (-1e-7000)\n");
    }

done:
    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);
    mpfr_clear(mx);
    pbf_clear(px);
    return failed;
}


static int check_large_scale_format(void)
{
    enum { DIGITS = 13000 };
    pbf_t px;
    mpfr_t mx;
    pbf_exp_t pe = 0;
    mpfr_exp_t me = 0;
    char *ps = NULL, *ms = NULL;
    int pr, mr, failed = 0;

    pbf_init2(px, 256);
    mpfr_init2(mx, 256);

    pr = pbf_set_str(px, "1.25", 10, PBF_RNDN);
    mr = mpfr_set_str(mx, "1.25", 10, MPFR_RNDN);

    if (pr != 0 || mr != 0) {
        printf("FORMAT: setup failure (PBF=%d, MPFR=%d)\n", pr, mr);
        failed = 1;
        goto done;
    }

    /*
     * For base 3, 13000 requested digits require about 20604 bits
     * of scaling. For x=1.25, the radix exponent g is zero, so this
     * exceeds PBF_EXACT_LIMIT (20000) in pbf_scaled_int().
     */
    ps = pbf_get_str(NULL, &pe, 3, DIGITS, px, PBF_RNDN);
    ms = mpfr_get_str(NULL, &me, 3, DIGITS, mx, MPFR_RNDN);

    if (!ps || !ms) {
        printf("FORMAT: export allocation failure\n");
        failed = 1;
    } else if (pe != (pbf_exp_t)me || strcmp(ps, ms) != 0) {
        printf("FORMAT: base-3 digit mismatch\n");
        printf("  PBF exponent : %ld\n", (long)pe);
        printf("  MPFR exponent: %ld\n", (long)me);
        printf("  PBF prefix   : %.80s\n", ps);
        printf("  MPFR prefix  : %.80s\n", ms);
        failed = 1;
    } else {
        printf("PASS: large-scale base-3 formatting (%d digits)\n", DIGITS);
    }

done:
    if (ps) pbf_free_str(ps);
    if (ms) mpfr_free_str(ms);
    mpfr_clear(mx);
    pbf_clear(px);
    return failed;
}

int main(void)
{
    int failures = 0;

    failures += check_large_scale_parse();
    failures += check_large_scale_format();
    failures += check_large_scale_parse_negative();

    printf("\nLarge-scale radix conversion failures: %d / 3\n", failures);
    return failures ? 1 : 0;
}

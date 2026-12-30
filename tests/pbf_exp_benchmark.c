#define _POSIX_C_SOURCE 200809L

#include <gmp.h>
#include <mpfr.h>

#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>

#define BATCHES 5
#define DEFAULT_ITERATIONS 200

static const pbf_prec_t precisions[] = {
    53, 128, 256, 512, 1024, 2048, 4000
};

static const char *inputs[] = {
    "0.125", "-0.125",
    "1", "-1",
    "10", "-10",
    "100", "-100"
};

static double now_seconds(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }

    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* Exact MPFR -> PBF conversion through a binary significand. */
static int mpfr_to_pbf_exact(pbf_ptr dst, mpfr_srcptr src)
{
    mpfr_exp_t e = 0;
    char *digits = mpfr_get_str(NULL, &e, 2, 0, src, MPFR_RNDN);

    if (!digits)
        return -1;

    size_t len = strlen(digits);
    size_t ndigits = len;

    if (digits[0] == '-' || digits[0] == '+')
        ndigits--;

    char *text = malloc(len + 48);
    if (!text) {
        mpfr_free_str(digits);
        return -1;
    }

    long shift = (long)e - (long)ndigits;
    snprintf(text, len + 48, "%sp%ld", digits, shift);

    int ret = pbf_set_str(dst, text, 2, PBF_RNDN);

    free(text);
    mpfr_free_str(digits);
    return ret;
}

/* Exact PBF -> MPFR conversion for the correctness check. */
static int pbf_to_mpfr_exact(mpfr_ptr dst, pbf_srcptr src)
{
    pbf_exp_t e = 0;

    char *digits = pbf_get_str(
        NULL, &e, 2,
        (size_t)pbf_get_prec(src),
        src, PBF_RNDN
    );

    if (!digits)
        return -1;

    int ret = mpfr_set_str(dst, digits, 2, MPFR_RNDN);

    if (ret == 0) {
        size_t n = strlen(digits);

        if (digits[0] == '-' || digits[0] == '+')
            n--;

        long shift = (long)e - (long)n;

        if (shift >= 0)
            mpfr_mul_2ui(dst, dst, (unsigned long)shift, MPFR_RNDN);
        else
            mpfr_div_2ui(dst, dst, (unsigned long)(-shift), MPFR_RNDN);
    }

    pbf_free_str(digits);
    return ret;
}

static int compare_results(
    pbf_srcptr pbf_result,
    mpfr_srcptr mpfr_result,
    mpfr_ptr converted
)
{
    if (pbf_to_mpfr_exact(converted, pbf_result) != 0)
        return 0;

    return mpfr_equal_p(converted, mpfr_result) != 0;
}

static void sort_doubles(double *values, size_t count)
{
    for (size_t i = 1; i < count; ++i) {
        double v = values[i];
        size_t j = i;

        while (j > 0 && values[j - 1] > v) {
            values[j] = values[j - 1];
            --j;
        }

        values[j] = v;
    }
}


static int benchmark_case(
    const char *input_text,
    pbf_prec_t precision,
    size_t iterations
)
{
    pbf_t px, old_result, new_result;
    mpfr_t mx, mpfr_result, converted;

    int status = -1;
    volatile int sink = 0;

    pbf_init2(px, precision);
    pbf_init2(old_result, precision);
    pbf_init2(new_result, precision);

    mpfr_init2(mx, (mpfr_prec_t)precision);
    mpfr_init2(mpfr_result, (mpfr_prec_t)precision);
    mpfr_init2(converted, (mpfr_prec_t)precision + 64);

    if (mpfr_set_str(mx, input_text, 10, MPFR_RNDN) != 0 &&
        mpfr_nan_p(mx)) {
        fprintf(stderr, "Input parsing failed: %s\n", input_text);
        goto cleanup;
    }

    if (mpfr_to_pbf_exact(px, mx) != 0) {
        fprintf(stderr, "MPFR-to-PBF conversion failed: %s\n",
                input_text);
        goto cleanup;
    }

    /* Reference result. */
    int mpfr_tern = mpfr_exp(mpfr_result, mx, MPFR_RNDN);

    /* Old implementation. */
    int old_tern = pbf_exp(old_result, px, PBF_RNDN);

    if (old_tern != mpfr_tern ||
        !compare_results(old_result, mpfr_result, converted)) {
        fprintf(stderr,
                "OLD CORRECTNESS FAILURE: input=%s precision=%ld "
                "PBF ternary=%d MPFR ternary=%d\n",
                input_text, (long)precision, old_tern, mpfr_tern);
        goto cleanup;
    }

    /* New implementation. */
    int new_tern = pbf_exp_new(new_result, px, PBF_RNDN);

    if (new_tern != mpfr_tern ||
        !compare_results(new_result, mpfr_result, converted)) {
        fprintf(stderr,
                "NEW CORRECTNESS FAILURE: input=%s precision=%ld "
                "PBF ternary=%d MPFR ternary=%d\n",
                input_text, (long)precision, new_tern, mpfr_tern);
        goto cleanup;
    }

    double old_times[BATCHES];
    double new_times[BATCHES];
    double mpfr_times[BATCHES];

    /* Warm-up. */
    for (int i = 0; i < 10; ++i) {
        sink += pbf_exp(old_result, px, PBF_RNDN);
        sink += pbf_exp_new(new_result, px, PBF_RNDN);
        sink += mpfr_exp(mpfr_result, mx, MPFR_RNDN);
    }

    /* Rotate execution order to reduce systematic timing bias. */
    for (int batch = 0; batch < BATCHES; ++batch) {
        double start;

        if (batch % 3 == 0) {
            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += pbf_exp(old_result, px, PBF_RNDN);
            old_times[batch] = now_seconds() - start;

            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += pbf_exp_new(new_result, px, PBF_RNDN);
            new_times[batch] = now_seconds() - start;

            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += mpfr_exp(mpfr_result, mx, MPFR_RNDN);
            mpfr_times[batch] = now_seconds() - start;
        } else if (batch % 3 == 1) {
            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += mpfr_exp(mpfr_result, mx, MPFR_RNDN);
            mpfr_times[batch] = now_seconds() - start;

            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += pbf_exp(old_result, px, PBF_RNDN);
            old_times[batch] = now_seconds() - start;

            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += pbf_exp_new(new_result, px, PBF_RNDN);
            new_times[batch] = now_seconds() - start;
        } else {
            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += pbf_exp_new(new_result, px, PBF_RNDN);
            new_times[batch] = now_seconds() - start;

            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += mpfr_exp(mpfr_result, mx, MPFR_RNDN);
            mpfr_times[batch] = now_seconds() - start;

            start = now_seconds();
            for (size_t i = 0; i < iterations; ++i)
                sink += pbf_exp(old_result, px, PBF_RNDN);
            old_times[batch] = now_seconds() - start;
        }
    }

    sort_doubles(old_times, BATCHES);
    sort_doubles(new_times, BATCHES);
    sort_doubles(mpfr_times, BATCHES);

    double old_ns =
        old_times[BATCHES / 2] * 1e9 / (double)iterations;
    double new_ns =
        new_times[BATCHES / 2] * 1e9 / (double)iterations;
    double mpfr_ns =
        mpfr_times[BATCHES / 2] * 1e9 / (double)iterations;

    printf("%-9s %5ld %12.1f %12.1f %12.1f %9.2fx %9.2fx\n",
           input_text,
           (long)precision,
           mpfr_ns,
           old_ns,
           new_ns,
           mpfr_ns > 0.0 ? old_ns / mpfr_ns : 0.0,
           old_ns > 0.0 ? new_ns / old_ns : 0.0);

    (void)sink;
    status = 0;

cleanup:
    mpfr_clear(converted);
    mpfr_clear(mpfr_result);
    mpfr_clear(mx);
    pbf_clear(new_result);
    pbf_clear(old_result);
    pbf_clear(px);

    return status;
}


int main(int argc, char **argv)
{
    size_t iterations = DEFAULT_ITERATIONS;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [iterations-per-batch]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (argc == 2) {
        char *end = NULL;
        unsigned long value = strtoul(argv[1], &end, 10);

        if (!end || *end != '\0' || value == 0 ||
            value > 10000000UL) {
            fprintf(stderr, "Invalid iteration count\n");
            return EXIT_FAILURE;
        }

        iterations = (size_t)value;
    }

    printf("MPFR vs PocketBignum old and new pbf_exp\n");
    printf("Rounding: nearest | Batches: %d | Iterations: %zu\n",
           BATCHES, iterations);
    printf("Times are median nanoseconds per operation.\n\n");

    printf("%-9s %5s %12s %12s %12s %9s %9s\n",
           "Input", "Bits", "MPFR (ns)", "Old (ns)", "New (ns)",
           "Old/MPFR", "New/Old");

    printf("--------------------------------------------------------------------------\n");

    int failures = 0;

    for (size_t pi = 0;
         pi < sizeof(precisions) / sizeof(precisions[0]);
         ++pi) {
        for (size_t xi = 0;
             xi < sizeof(inputs) / sizeof(inputs[0]);
             ++xi) {
            if (benchmark_case(inputs[xi], precisions[pi],
                               iterations) != 0)
                failures++;
        }
    }

    printf("\nCases: %zu | Failures: %d\n",
           (sizeof(precisions) / sizeof(precisions[0])) *
           (sizeof(inputs) / sizeof(inputs[0])),
           failures);

    pbf_free_cache();

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

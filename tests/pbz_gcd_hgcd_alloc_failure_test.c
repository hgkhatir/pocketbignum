#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

static unsigned allocation_count;
static unsigned fail_at;

static void test_abort_handler(const char *msg)
{
    fprintf(stderr, "PBN_ABORT called: %s\n", msg);
}

#define PBN_ABORT(msg) test_abort_handler(msg)
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static void *counting_alloc(size_t n)
{
    allocation_count++;

    if (allocation_count == fail_at) {
        fprintf(stderr, "Injected HGCD allocation failure #%u: %zu bytes\n",
                allocation_count, n);
        return NULL;
    }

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

static int child_hgcd_failure(unsigned failure_index)
{
    pbz_t a, b, g;

    pbz_init(a);
    pbz_init(b);
    pbz_init(g);

    pbz_set_ui(a, 1);
    pbz_set_ui(b, 1);

    pbz_mul_2exp(a, a, 1000 * PBN_B - 1);
    pbz_mul_2exp(b, b, 1000 * PBN_B - 2);

    pbz_add_ui(a, a, 123);
    pbz_add_ui(b, b, 456);

    if (SIZ(a) < PBN_GCD_HGCD_THRESHOLD ||
        SIZ(b) < PBN_GCD_HGCD_THRESHOLD) {
        fprintf(stderr, "FAIL: operands do not reach HGCD threshold\n");
        return 2;
    }

    allocation_count = 0;
    fail_at = failure_index;

    pbn_set_memory_functions(
        counting_alloc, counting_realloc, counting_free);

    pbz_gcd(g, a, b);

    /* Reaching here means the injected failure was not handled. */
    fprintf(stderr,
            "FAIL: allocation #%u was not reached or not handled "
            "(observed %u allocations)\n",
            failure_index, allocation_count);

    return 42;
}

int main(void)
{
    const unsigned total_allocations = 69;
    unsigned i;

    for (i = 1; i <= total_allocations; i++) {
        pid_t pid = fork();
        int status;

        if (pid < 0) {
            perror("fork");
            return EXIT_FAILURE;
        }

        if (pid == 0)
            _exit(child_hgcd_failure(i));

        if (waitpid(pid, &status, 0) != pid) {
            perror("waitpid");
            return EXIT_FAILURE;
        }

        if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGABRT) {
            fprintf(stderr, "FAIL: allocation #%u did not cause SIGABRT",
                    i);

            if (WIFEXITED(status))
                fprintf(stderr, " (exit status %d)", WEXITSTATUS(status));

            fputc('\n', stderr);
            return EXIT_FAILURE;
        }
    }

    printf("HGCD allocation-failure checks: %u\n", total_allocations);
    printf("Failures: 0\n");
    return EXIT_SUCCESS;
}

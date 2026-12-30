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
        fprintf(stderr, "Injected allocation failure at #%u: %zu bytes\n",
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

static int child_gcd_workspace(void)
{
    pbz_t a, b, g;

    pbz_init(a);
    pbz_init(b);
    pbz_init(g);

    /* Each operand has exactly 256 limbs on a 64-bit limb build. */
    pbz_set_ui(a, 1);
    pbz_set_ui(b, 1);

    /* Construct large values using shifts, without further input parsing. */
    pbz_mul_2exp(a, a, 256 * PBN_B - 1);
    pbz_mul_2exp(b, b, 255 * PBN_B - 1);

    /* Make both values nonzero and distinct. */
    pbz_add_ui(a, a, 123);
    pbz_add_ui(b, b, 456);

    allocation_count = 0;
    fail_at = 1;

    pbn_set_memory_functions(
        counting_alloc, counting_realloc, counting_free);

    pbz_gcd(g, a, b);

    /* Reaching here means the workspace failure was not handled. */
    pbz_clears(a, b, g, (pbz_ptr)NULL);
    return 42;
}

int main(void)
{
    pid_t pid = fork();
    int status;

    if (pid < 0) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0)
        _exit(child_gcd_workspace());

    if (waitpid(pid, &status, 0) != pid) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        printf("PASS: GCD workspace allocation failure "
               "terminates with SIGABRT\n");
        return EXIT_SUCCESS;
    }

    if (WIFEXITED(status))
        fprintf(stderr, "FAIL: child exited with status %d\n",
                WEXITSTATUS(status));
    else
        fprintf(stderr, "FAIL: child did not terminate with SIGABRT\n");

    return EXIT_FAILURE;
}

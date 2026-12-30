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

static int child_lucas_workspace(void)
{
    pbz_t n;

    pbz_init(n);

    if (pbz_set_str(n, "1000000007", 10) != 0) {
        pbz_clear(n);
        return 2;
    }

    /*
     * The allocation trace for this input shows:
     * allocations 1-5: setup and Miller-Rabin;
     * allocation 6: pbn_strong_lucas() workspace (8 * 1 limbs = 64 bytes).
     */
    allocation_count = 0;
    fail_at = 6;

    pbn_set_memory_functions(
        counting_alloc, counting_realloc, counting_free);

    (void)pbz_probab_prime_p(n, 25);

    /* Reaching here means the Lucas workspace failure was not handled. */
    pbz_clear(n);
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
        _exit(child_lucas_workspace());

    if (waitpid(pid, &status, 0) != pid) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        printf("PASS: strong Lucas workspace allocation failure "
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

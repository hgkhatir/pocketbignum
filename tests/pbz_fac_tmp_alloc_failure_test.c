#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

static size_t fail_size;

static void test_abort_handler(const char *msg)
{
    fprintf(stderr, "PBN_ABORT called: %s\n", msg);
}

#define PBN_ABORT(msg) test_abort_handler(msg)
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static void *failing_alloc(size_t n)
{
    if (n == fail_size) {
        fprintf(stderr, "Injected allocation failure: %zu bytes\n", n);
        return NULL;
    }
    return malloc(n);
}

static void *failing_realloc(void *p, size_t old_n, size_t new_n)
{
    (void)old_n;
    return realloc(p, new_n);
}

static void failing_free(void *p, size_t n)
{
    (void)n;
    free(p);
}

static int child_factorial(size_t target_size)
{
    pbz_t result;

    pbz_init(result);

    fail_size = target_size;
    pbn_set_memory_functions(
        failing_alloc, failing_realloc, failing_free);

    pbz_fac_ui(result, 200);

    /* Reaching here means the requested allocation did not fail. */
    pbz_clear(result);
    return 42;
}

static int expect_sigabrt(const char *name, size_t size)
{
    pid_t pid = fork();
    int status;

    if (pid < 0) {
        perror("fork");
        return 0;
    }

    if (pid == 0)
        _exit(child_factorial(size));

    if (waitpid(pid, &status, 0) != pid) {
        perror("waitpid");
        return 0;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        printf("PASS: %s failure terminates with SIGABRT\n", name);
        return 1;
    }

    if (WIFEXITED(status))
        fprintf(stderr, "FAIL: %s exited with status %d\n",
                name, WEXITSTATUS(status));
    else
        fprintf(stderr, "FAIL: %s did not terminate with SIGABRT\n", name);

    return 0;
}

int main(void)
{
    const size_t sieve_bytes = 200 / 2 + 1;
    const size_t packed_bytes = (200 / 2 + 2) * sizeof(pbn_limb);
    int passed = 0;

    printf("Factorial sieve allocation: %zu bytes\n", sieve_bytes);
    printf("Packed-factor allocation: %zu bytes\n", packed_bytes);

    passed += expect_sigabrt("factorial sieve", sieve_bytes);
    passed += expect_sigabrt("prime-swing packed-factor buffer", packed_bytes);

    printf("Passed: %d/2\n", passed);
    return passed == 2 ? EXIT_SUCCESS : EXIT_FAILURE;
}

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

static int child_sqrtrem(size_t target_size)
{
    pbz_t x, root, rem;

    pbz_init(x);
    pbz_init(root);
    pbz_init(rem);

    /* Construct x = 2^4095 before enabling allocation failure. */
    pbz_set_ui(x, 1);
    pbz_mul_2exp(x, x, 4095);

    fail_size = target_size;
    pbn_set_memory_functions(
        failing_alloc, failing_realloc, failing_free);

    pbz_sqrtrem(root, rem, x);

    /* Reaching here means the targeted allocation did not fail. */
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
        _exit(child_sqrtrem(size));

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
    const size_t workspace_limbs = 320;
    const size_t workspace_bytes = workspace_limbs * sizeof(pbn_limb);

    printf("Square-root workspace: %zu limbs, %zu bytes\n",
           workspace_limbs, workspace_bytes);

    if (PBN_B != 64) {
        fprintf(stderr, "This test's expected workspace assumes 64-bit limbs\n");
        return EXIT_FAILURE;
    }

    return expect_sigabrt(
        "square-root workspace", workspace_bytes)
        ? EXIT_SUCCESS : EXIT_FAILURE;
}

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

static void test_abort_handler(const char *msg)
{
    fprintf(stderr, "PBN_ABORT called: %s\n", msg);
}

#define PBN_ABORT(msg) test_abort_handler(msg)
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static void *fail_alloc(size_t n)
{
    (void)n;
    return NULL;
}

static void *unused_realloc(void *p, size_t old_size, size_t new_size)
{
    (void)p;
    (void)old_size;
    (void)new_size;
    return NULL;
}

static void unused_free(void *p, size_t n)
{
    (void)n;
    free(p);
}

static int child_mul_test(void)
{
    pbn_limb a[64] = {0};
    pbn_limb b[64] = {0};
    pbn_limb r[128];

    a[0] = 3;
    b[0] = 5;

    pbn_set_memory_functions(fail_alloc, unused_realloc, unused_free);

    /* 64 limbs enters the recursive multiplication path. */
    pbn_n_mul(r, a, 64, b, 64);

    return 42;
}

static int child_sqr_test(void)
{
    pbn_limb a[64] = {0};
    pbn_limb r[128];

    a[0] = 7;

    pbn_set_memory_functions(fail_alloc, unused_realloc, unused_free);

    /* 64 limbs enters the recursive squaring path. */
    pbn_n_sqr(r, a, 64);

    return 42;
}

static int expect_sigabrt(const char *name, int (*child_fn)(void))
{
    pid_t pid = fork();
    int status;

    if (pid < 0) {
        perror("fork");
        return 0;
    }

    if (pid == 0)
        _exit(child_fn());

    if (waitpid(pid, &status, 0) != pid) {
        perror("waitpid");
        return 0;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        printf("PASS: %s allocation failure terminates with SIGABRT\n", name);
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
    int passed = 0;

    passed += expect_sigabrt("multiplication scratch", child_mul_test);
    passed += expect_sigabrt("squaring scratch", child_sqr_test);

    printf("Passed: %d/2\n", passed);
    return passed == 2 ? 0 : 1;
}

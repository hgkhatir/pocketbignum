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

static int child_test(void)
{
    pbz_t n, d, q, r;

    pbz_init2(n, 20000);
    pbz_init2(d, 10000);
    pbz_init(q);
    pbz_init(r);

    pbz_set_ui(n, 1);
    pbz_mul_2exp(n, n, 15000);
    pbz_set_ui(d, 1);
    pbz_mul_2exp(d, d, 7500);

    /* Ensure the division requires a heap temporary. */
    pbn_set_memory_functions(fail_alloc, unused_realloc, unused_free);

    pbz_tdiv_qr(q, r, n, d);

    /* Reaching this point means allocation failure was not fail-stop. */
    return 42;
}

int main(void)
{
    pid_t pid = fork();
    int status;

    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0)
        _exit(child_test());

    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return 1;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        puts("PASS: PBN_TMP_GET allocation failure terminates with SIGABRT");
        return 0;
    }

    if (WIFEXITED(status))
        fprintf(stderr, "FAIL: child exited with status %d\n", WEXITSTATUS(status));
    else
        fprintf(stderr, "FAIL: child did not terminate with SIGABRT\n");

    return 1;
}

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
    if (allocation_count == fail_at)
        return NULL;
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

static int prepare(
    pbz_ptr b, pbz_ptr e, pbz_ptr m, pbz_ptr r,
    const char *base, const char *exponent, const char *modulus)
{
    pbz_init(b);
    pbz_init(e);
    pbz_init(m);
    pbz_init(r);

    return pbz_set_str(b, base, 10) == 0 &&
           pbz_set_str(e, exponent, 10) == 0 &&
           pbz_set_str(m, modulus, 10) == 0;
}

static int child_general_odd(void)
{
    pbz_t b, e, m, r;

    if (!prepare(
        b, e, m, r,
        "123456789012345678901234567890123456789",
        "123456789012345678901234567890123456789",
        "340282366920938463463374607431768211507"))
        return 2;

    /* Four allocations precede the Montgomery table in this test case. */
    allocation_count = 0;
    fail_at = 4;
    pbn_set_memory_functions(
        counting_alloc, counting_realloc, counting_free);

    pbz_powm(r, b, e, m);
    return 42;
}

static int child_small_odd(void)
{
    pbz_t b, e, m, r;

    if (!prepare(
        b, e, m, r,
        "123456789012345678901234567890123456789",
        "123456789012345678901234567890123456789",
        "18446744073709551557"))
        return 2;

    /* The first allocation is the quotient scratch buffer. */
    allocation_count = 0;
    fail_at = 1;
    pbn_set_memory_functions(
        counting_alloc, counting_realloc, counting_free);

    pbz_powm(r, b, e, m);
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
        printf("PASS: %s allocation failure terminates with SIGABRT\n",
               name);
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

    passed += expect_sigabrt(
        "general odd Montgomery table", child_general_odd);
    passed += expect_sigabrt(
        "small odd quotient scratch", child_small_odd);

    printf("Passed: %d/2\n", passed);
    return passed == 2 ? 0 : 1;
}

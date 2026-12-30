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

static void *unused_realloc(void *p, size_t old_n, size_t new_n)
{
    (void)p;
    (void)old_n;
    (void)new_n;
    return NULL;
}

static void unused_free(void *p, size_t n)
{
    (void)n;
    free(p);
}

static int child_test(void)
{
    pbz_t z;
    static const unsigned char data[] = {0x12, 0x34, 0x56, 0x78};

    pbz_init(z);
    pbz_set_ui(z, 12345);

    /* Fail the temporary object's first limb allocation. */
    pbn_set_memory_functions(
        fail_alloc, unused_realloc, unused_free);

    pbz_import(z, sizeof(data), -1, 1, 0, 0, data);

    /* Reaching here means the failure was not fail-stop. */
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
        _exit(child_test());

    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        puts("PASS: pbz_import allocation failure terminates with SIGABRT");
        return EXIT_SUCCESS;
    }

    if (WIFEXITED(status))
        fprintf(stderr, "FAIL: child exited with status %d\n",
                WEXITSTATUS(status));
    else
        fprintf(stderr, "FAIL: child did not terminate with SIGABRT\n");

    return EXIT_FAILURE;
}

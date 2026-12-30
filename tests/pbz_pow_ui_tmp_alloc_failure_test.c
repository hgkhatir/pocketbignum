#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

static unsigned allocation_count;
static size_t failed_allocation_size;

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

    if (allocation_count == 1) {
        failed_allocation_size = n;
        fprintf(stderr,
                "Injected allocation failure at #%u: %zu bytes\n",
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

static int child_pow_ui_workspace(void)
{
    pbz_t b, r;

    pbz_init(b);
    pbz_init(r);

    /* Construct a 100-limb base before installing the failing allocator. */
    pbz_set_ui(b, 1);
    pbz_mul_2exp(b, b, 100 * PBN_B - 1);
    pbz_add_ui(b, b, 123);

    allocation_count = 0;
    failed_allocation_size = 0;

    pbn_set_memory_functions(
        counting_alloc, counting_realloc, counting_free);

    pbz_pow_ui(r, b, 2);

    /* Reaching here means the workspace failure was not handled. */
    pbz_clears(b, r, (pbz_ptr)NULL);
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
        _exit(child_pow_ui_workspace());

    if (waitpid(pid, &status, 0) != pid) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        printf("PASS: pbz_pow_ui workspace allocation failure "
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

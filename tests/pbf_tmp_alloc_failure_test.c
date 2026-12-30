#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

/* Deliberately returning abort handler. */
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
    (void)p;
    (void)n;
}

int main(void)
{
    pid_t pid;
    int status;

    pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        pbf_tmp_t tmp;

        pbn_set_memory_functions(
            fail_alloc,
            unused_realloc,
            unused_free
        );

        /* 512 bits requires 8 limbs, exceeding PBF_TMPN (6). */
        (void)pbf_tmp_init(&tmp, 512);

        /* Reaching this point means the fail-stop behavior failed. */
        _exit(99);
    }

    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return 1;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        puts("PASS: allocation failure terminates with SIGABRT");
        return 0;
    }

    if (WIFEXITED(status)) {
        fprintf(stderr, "FAIL: child exited with status %d\n",
                WEXITSTATUS(status));
    } else {
        fprintf(stderr, "FAIL: unexpected child termination\n");
    }

    return 1;
}

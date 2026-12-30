#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static void abort_handler(const char *msg)
{
    fprintf(stderr, "PBN_ABORT: %s\n", msg);
}

#define PBN_ABORT(msg) abort_handler(msg)
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int run_child(pbn_bitcnt shift)
{
    pbz_t x;
    pbz_init(x);
    pbz_set_ui(x, 1);
    pbz_mul_2exp(x, x, shift);
    pbz_clear(x);
    return 0;
}

static int expect_abort(pbn_bitcnt shift)
{
    pid_t pid = fork();
    int status;

    if (pid < 0)
        return 0;
    if (pid == 0)
        _exit(run_child(shift));

    if (waitpid(pid, &status, 0) < 0)
        return 0;

    return WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
}

int main(void)
{
    pbn_bitcnt too_large = (pbn_bitcnt)INT_MAX * PBN_B;

    if (!expect_abort(too_large)) {
        fprintf(stderr, "FAIL: oversized shift did not fail-stop\n");
        return EXIT_FAILURE;
    }

    puts("PASS: oversized shift fails safely before allocation");
    return EXIT_SUCCESS;
}

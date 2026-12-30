#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <limits.h>

static void abort_handler(const char *msg)
{
    fprintf(stderr, "PBN_ABORT: %s\n", msg);
}

#define PBN_ABORT(msg) abort_handler(msg)
#define PBN_IMPLEMENTATION
#include "../pocketbignum.h"

static int run_child(int ceiling)
{
    pbz_t x, r;

    pbz_inits(x, r, NULL);
    pbz_set_si(x, ceiling ? 1 : -1);

    if (ceiling)
        pbz_cdiv_r_2exp(r, x, ULONG_MAX);
    else
        pbz_fdiv_r_2exp(r, x, ULONG_MAX);

    pbz_clears(x, r, NULL);
    return 0;
}

static int expect_abort(int ceiling)
{
    pid_t pid = fork();
    int status;

    if (pid < 0)
        return 0;
    if (pid == 0)
        _exit(run_child(ceiling));

    if (waitpid(pid, &status, 0) < 0)
        return 0;

    return WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
}

int main(void)
{
    if (!expect_abort(0)) {
        fprintf(stderr, "FAIL: huge floor remainder did not fail-stop\n");
        return EXIT_FAILURE;
    }

    if (!expect_abort(1)) {
        fprintf(stderr, "FAIL: huge ceiling remainder did not fail-stop\n");
        return EXIT_FAILURE;
    }

    puts("PASS: adjusted huge remainders fail safely before allocation");
    return EXIT_SUCCESS;
}

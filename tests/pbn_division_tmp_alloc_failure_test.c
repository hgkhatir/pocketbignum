#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

static long allocation_count;
static long fail_at;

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

static void *counting_realloc(void *p, size_t old_size, size_t new_size)
{
    (void)old_size;
    return realloc(p, new_size);
}

static void counting_free(void *p, size_t n)
{
    (void)n;
    free(p);
}

static int child_division_test(pbn_size nn, pbn_size dn,
                               long allocation_to_fail)
{
    pbz_t n, d, q, r;
    pbn_limb *np, *dp;
    pbn_size i;

    pbz_init(n);
    pbz_init(d);
    /* hassan: Preallocate outputs so failure injection isolates
     * internal division temporaries, not result-storage allocation.
     */
    pbz_init2(q, (pbn_bitcnt)((nn - dn + 1) * PBN_LIMB_BITS));
    pbz_init2(r, (pbn_bitcnt)(dn * PBN_LIMB_BITS));

    /* Prepare operands before enabling the failing allocator. */
    pbz_realloc2(n, (pbn_bitcnt)(nn * PBN_LIMB_BITS));
    pbz_realloc2(d, (pbn_bitcnt)(dn * PBN_LIMB_BITS));

    np = PTR(n);
    dp = PTR(d);

    for (i = 0; i < nn; i++)
        np[i] = (pbn_limb)(i + 0x1234567);

    for (i = 0; i < dn; i++)
        dp[i] = (pbn_limb)(i + 0x7654321);

    /* Ensure normalized, nonzero top limbs. */
    np[nn - 1] |= (pbn_limb)1 << (PBN_LIMB_BITS - 1);
    dp[dn - 1] |= (pbn_limb)1 << (PBN_LIMB_BITS - 1);

    SIZ(n) = (int)nn;
    SIZ(d) = (int)dn;



    allocation_count = 0;
    fail_at = allocation_to_fail;

    pbn_set_memory_functions(counting_alloc,
                             counting_realloc,
                             counting_free);

    pbz_tdiv_qr(q, r, n, d);

    /* Reaching this point means the requested allocation did not fail. */
    return 42;
}

struct test_case {
    const char *name;
    pbn_size nn;
    pbn_size dn;
    long fail_at;
};

static int expect_sigabrt(const struct test_case *tc)
{
    pid_t pid = fork();
    int status;

    if (pid < 0) {
        perror("fork");
        return 0;
    }

    if (pid == 0)
        _exit(child_division_test(tc->nn, tc->dn, tc->fail_at));

    if (waitpid(pid, &status, 0) != pid) {
        perror("waitpid");
        return 0;
    }

    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT) {
        printf("PASS: %s (allocation %ld)\n",
               tc->name, tc->fail_at);
        return 1;
    }

    if (WIFEXITED(status))
        fprintf(stderr, "FAIL: %s exited with status %d\n",
                tc->name, WEXITSTATUS(status));
    else
        fprintf(stderr, "FAIL: %s did not terminate with SIGABRT\n",
                tc->name);

    return 0;
}



int main(void)
{
    static const struct test_case cases[] = {
        /*
         * Public pbz_div_qr temporary is allocation 1.
         * Internal unbalanced temporary is allocation 2.
         */
        { "unbalanced outer scratch", 210, 141, 2 },

        /*
         * DC public temporary = 1.
         * pbn_n_tdiv_qr_dc normalization buffer = 2.
         * First pbn_dc_divrem recursive scratch = 3.
         */
        { "DC normalization scratch", 169, 100, 2 },
        { "DC recursive scratch",     169, 100, 3 },

        /*
         * Recursive pbn_dc_divrem reaches smaller calls.
         * These allocation indices are exploratory and will be
         * confirmed from the observed allocation count.
         */
        { "DC nested scratch",        169, 100, 4 },
        { "DC deeper scratch",        169, 100, 5 },
        { "DC later scratch 1", 169, 100, 6 },
        { "unbalanced multiplication scratch", 210, 141, 9 },

    };

    size_t i;
    int passed = 0;

    printf("PocketBignum division temporary allocation failures\n");

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        passed += expect_sigabrt(&cases[i]);

    printf("\nPassed: %d/%zu\n",
           passed, sizeof(cases) / sizeof(cases[0]));

    return passed == (int)(sizeof(cases) / sizeof(cases[0])) ? 0 : 1;
}

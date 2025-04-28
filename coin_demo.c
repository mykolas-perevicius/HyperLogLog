/* Geometric coin demo – ANSI C89 – accuracy unchanged (prob test) */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>

static void coin_inc(unsigned *k)
{
    double p = ldexp(1.0, -(int)(*k));    /* 2^-k */
    if ((double)rand() / RAND_MAX < p) ++(*k);
}
static double coin_est(unsigned k) { return ldexp(1.0, (int)k); }

int main(void)
{
    unsigned k = 0, i;
    const unsigned STEP  = 100000;
    const unsigned TOTAL = 1000000;

    puts("\n=== Geometric Coin (Slide 11) ===");
    printf("Memory used: %lu bytes\n", (unsigned long)sizeof(k));
    puts("Expected relative error: ≈ 100 % (the point is ‘it’s jumpy’)");

    srand((unsigned)time(NULL));

    for (i = 1; i <= TOTAL; ++i)
    {
        coin_inc(&k);
        if (i % STEP == 0)
        {
            double est = coin_est(k);
            double abs = fabs(est - (double)i);
            double rel = abs / (double)i * 100.0;
            printf("%7u items | register=%2u | estimate=%-.0f | rel=%.2f %%\n",
                   i, k, est, rel);
        }
    }
    {
        double est = coin_est(k);
        double abs = fabs(est - (double)TOTAL);
        double rel = abs / (double)TOTAL * 100.0;
        printf("SUMMARY — final items=%u, estimate=%-.0f, abs=%-.0f, rel=%.2f %%\n",
               TOTAL, est, abs, rel);
        puts("TIE-IN  — Nice trick but noisy. Let’s compress it into **one byte**.");
    }
    return 0;
}

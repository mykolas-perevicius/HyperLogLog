/* Morris counter demo – ANSI C89 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>

static void morris_inc(unsigned char *c)
{
    double p = ldexp(1.0, -(int)(*c));
    if ((double)rand() / RAND_MAX < p && *c < 255) ++(*c);
}
static double morris_est(unsigned char c) { return ldexp(1.0, (int)c); }

int main(void)
{
    unsigned char C = 0;
    const unsigned STEP = 100000, TOTAL = 1000000;
    unsigned i;

    puts("\n=== Morris Counter (Slide 12) ===");
    printf("Memory used: %lu byte\n", (unsigned long)sizeof(C));
    puts("Expected relative error: ≈ 78 %");

    srand((unsigned)time(NULL));

    for (i = 1; i <= TOTAL; ++i)
    {
        morris_inc(&C);
        if (i % STEP == 0)
        {
            double est = morris_est(C);
            double rel = fabs(est - (double)i) / i * 100.0;
            printf("%7u items | byte=%3u | estimate=%-.0f | rel=%.2f %%\n",
                   i, C, est, rel);
        }
    }
    {
        double est = morris_est(C);
        double rel = fabs(est - (double)TOTAL) / TOTAL * 100.0;
        printf("SUMMARY — final items=%u, estimate=%-.0f, rel=%.2f %%\n",
               TOTAL, est, rel);
        puts("TIE-IN  — Still noisy. Next: Flajolet-Martin’s bitmap of rare hashes.");
    }
    return 0;
}

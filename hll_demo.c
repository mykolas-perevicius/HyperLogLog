/* HyperLogLog demo (p=10,m=1024) – ANSI C89 – uniform hash */
#include <stdio.h>
#include <math.h>

#define P 10
#define M (1U << P)

/* SplitMix-style avalanche for 32-bit */
static unsigned long mix32(unsigned long x)
{
    x += 0x9e3779b9UL;
    x ^= x >> 16;
    x *= 0x85ebca6bUL;
    x ^= x >> 13;
    x *= 0xc2b2ae35UL;
    x ^= x >> 16;
    return x;
}

static int rho32(unsigned long v)
{
    int r = 0; if (v == 0) return 32;
    while ((v & 1UL) == 0) { ++r; v >>= 1; } return r;
}

static void hll_add(unsigned char *R, unsigned long i)
{
    unsigned long h = mix32(i);
    unsigned long j = h & (M - 1);
    int r = rho32(h >> P) + 1;
    if (r > R[j]) R[j] = (unsigned char)r;
}
static double hll_est(const unsigned char *R, unsigned *V_out)
{
    double inv = 0.0; unsigned V = 0, j;
    for (j = 0; j < M; ++j) { inv += ldexp(1.0, -R[j]); if (!R[j]) ++V; }
    if (V_out) *V_out = V;

    {
        double alpha = 0.7213 / (1.0 + 1.079 / M);
        double E = alpha * M * M / inv;
        if (E < 2.5 * M && V) E = M * log((double)M / V);
        return E;
    }
}

int main(void)
{
    unsigned char R[M] = {0};
    const unsigned long STEP  = 2000000UL;     /* every 2 M */
    const unsigned long TOTAL = 20000000UL;    /* 20 M keys */
    unsigned long i;

    puts("\n=== HyperLogLog (p=10, m=1024) — Slide 15 ===");
    printf("Memory used: %u bytes\n", (unsigned)M);
    {
        double expErr = 1.04 / sqrt((double)M);
        printf("Expected relative error: %.2f %%\n", expErr * 100.0);
    }

    for (i = 1; i <= TOTAL; ++i)
    {
        hll_add(R, i);        /* i is unique; mix32 gives uniform 32-bit hash */

        if (i % STEP == 0)
        {
            unsigned V = 0;
            double est = hll_est(R, &V);
            double rel = fabs(est - (double)i) / i * 100.0;
            printf("%8lu items | empty=%4u | estimate=%-.0f | rel=%.2f %%\n",
                   i, V, est, rel);
        }
    }
    {
        unsigned V = 0;
        double est = hll_est(R, &V);
        double rel = fabs(est - (double)TOTAL) / TOTAL * 100.0;
        printf("SUMMARY — final items=%lu, estimate=%-.0f, rel=%.2f %%\n",
               TOTAL, est, rel);
        puts("TIE-IN  — ±3 % with ~1 KB → the ‘1 ½ kB vs 8 TB’ mic-drop.");
    }
    return 0;
}

/* LogLog demo (p = 7 → m = 128) – ANSI C89 – SplitMix32 */
#include <stdio.h>
#include <math.h>

#define P 7
#define M (1U << P)

/* --- 32-bit SplitMix avalanche — no long long, ANSI-C89 --- */
static unsigned long sm32_state = 0xCAFEBABEU;
static unsigned long splitmix32(void)
{
    unsigned long z = (sm32_state += 0x9E3779B9UL);
    z ^= z >> 15;  z *= 0x85EBCA6BUL;
    z ^= z >> 13;  z *= 0xC2B2AE35UL;
    return z ^ (z >> 16);
}
static int rho32(unsigned long v)
{
    int r = 0; if (v == 0) return 32;
    while ((v & 1UL) == 0) { ++r; v >>= 1; }
    return r;
}
/* ---------------------------------------------------------- */

static void ll_add(unsigned char *R)
{
    unsigned long h = splitmix32();
    unsigned long j = h & (M - 1);        /* bucket 0…127        */
    int r = rho32(h >> P);                /* **store ρ (NOT ρ+1)** */
    if (r > R[j]) R[j] = (unsigned char)r;
}

static double ll_est(const unsigned char *R)
{
    double sum = 0.0;
    unsigned j, Z = 0;                    /* # zero registers    */
    double E;                             /* estimator           */

    for (j = 0; j < M; ++j) {
        sum += ldexp(1.0, R[j]);          /* add 2^{M[j]}        */
        if (R[j] == 0) ++Z;
    }

    E = 0.709 * M * (sum / M);            /* α_128 ≈ 0.709       */

    /* small-range linear counting (same idea as HLL) */
    if (Z && E < 2.5 * M)
        E = M * log((double)M / Z);

    return E;
}

int main(void)
{
    unsigned char R[M] = {0};
    const unsigned long STEP  = 100000UL;   /* progress print      */
    const unsigned long TOTAL = 1000000UL;  /* stream size         */
    unsigned long i;

    puts("\n=== LogLog (p=7, m=128) ===");
    printf("Memory used: %u bytes\n", (unsigned)M);
    {
        double expErr = 1.30 / sqrt((double)M);  /* ≈11.5 % */
        printf("Expected relative error: %.2f %%\n", expErr * 100.0);
    }

    for (i = 1; i <= TOTAL; ++i) {
        ll_add(R);
        if (i % STEP == 0) {
            double est = ll_est(R);
            double rel = fabs(est - (double)i) / i * 100.0;
            printf("%7lu items | est=%-.0f | rel=%.2f %%\n", i, est, rel);
        }
    }
    {
        double est = ll_est(R);
        double rel = fabs(est - (double)TOTAL) / TOTAL * 100.0;
        printf("SUMMARY — final items=%lu, estimate=%-.0f, rel=%.2f %%\n",
               TOTAL, est, rel);
        puts("TIE-IN  — With variance tamed, HyperLogLog adds harmonic mean "
             "and bias tables for a final accuracy boost.");
    }
    return 0;
}

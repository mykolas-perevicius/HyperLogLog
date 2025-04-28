/* Flajolet-Martin bitmap – 2×32-bit = 64-bit – ANSI C89 */
#include <stdio.h>
#include <math.h>

/* 32-bit SplitMix avalanche */
static unsigned long sm32_state = 0xDEADBEEFUL;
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

static void fm_update(unsigned long bits[2])
{
    unsigned long h = splitmix32();
    int idx = rho32(h);                  /* 0-31 */
    if (idx < 32)      bits[0] |= 1UL << idx;
    else if (idx < 64) bits[1] |= 1UL << (idx - 32);
}

static double fm_est(const unsigned long bits[2])
{
    int R = 0;
    while (R < 32 && (bits[0] & (1UL << R))) ++R;
    if (R == 32)
        while (R < 64 && (bits[1] & (1UL << (R - 32)))) ++R;

    return ldexp(1.0, R) / 0.77351;      /* φ works fine for 64-bit too */
}

int main(void)
{
    unsigned long bits[2] = {0,0};
    unsigned long i;
    const unsigned long STEP = 100000UL, TOTAL = 1000000UL;

    puts("\n=== Flajolet–Martin Bitmap (64-bit) ===");
    printf("Memory used: %lu bytes\n", (unsigned long)sizeof(bits));
    puts("Expected relative error: ≈ 30 %");

    for (i = 1; i <= TOTAL; ++i) {
        fm_update(bits);
        if (i % STEP == 0) {
            double est = fm_est(bits);
            double rel = fabs(est - (double)i) / i * 100.0;
            printf("%7lu items | est=%-.0f | rel=%.2f %%\n", i, est, rel);
        }
    }
    {
        double est = fm_est(bits);
        double rel = fabs(est - (double)TOTAL) / TOTAL * 100.0;
        printf("SUMMARY — final items=%lu, estimate=%-.0f, rel=%.2f %%\n",
               TOTAL, est, rel);
        puts("TIE-IN  — Variance still big; averaging many FMs ⇒ LogLog.");
    }
    return 0;
}

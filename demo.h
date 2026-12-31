#include "counters.h"
#include <stdio.h>

static int demo(const char *name, size_t bytes, unsigned total,
                void (*add)(uint32_t), double (*estimate)(void))
{
    printf("\n=== %s ===\nMemory used: %zu bytes\n", name, bytes);
    for (unsigned i = 1; i <= total; ++i) {
        add(i);
        if (i % (total / 10) == 0) {
            double est = estimate();
            printf("%sitems=%u, estimate=%.0f, rel=%.2f %%\n",
                   i == total ? "SUMMARY — final " : "", i, est,
                   100 * fabs(est / i - 1));
        }
    }
    return 0;
}

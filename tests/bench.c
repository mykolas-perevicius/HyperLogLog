#include "../hll.h"
#include "../counters.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { SEEDS = 32 };
int main(void)
{
    const unsigned points[] = {1,10,100,1000,10000,100000,1000000,10000000};
    puts("p keys old_RMS% new_RMS% old_Mkeys/s new_Mkeys/s");
    for (unsigned p = 8; p <= 14; p += 2) {
        unsigned m = 1u << p;
        double err[8][2] = {{0}}, elapsed[8][2] = {{0}};
        for (unsigned seed = 1; seed <= SEEDS; ++seed) {
            uint8_t *regs = calloc(m, 1);
            hll *s = hll_create(p, seed);
            assert(regs && s);
            unsigned prev = 0;
            for (unsigned j = 0; j < 8; ++j) {
                unsigned n = points[j];
                clock_t start = clock();
                for (unsigned i = prev + 1; i <= n; ++i)
                    reg_add(regs, p, hash32(i, seed));
                clock_t mid = clock();
                for (uint64_t i = prev + 1; i <= n; ++i)
                    assert(hll_add(s, &i, sizeof i));
                clock_t end = clock();
                elapsed[j][0] += (double)(mid-start) / CLOCKS_PER_SEC;
                elapsed[j][1] += (double)(end-mid) / CLOCKS_PER_SEC;
                double e[] = {reg_est(regs, m, 1)/n - 1, hll_estimate(s)/n - 1};
                for (int k = 0; k < 2; ++k) err[j][k] += e[k]*e[k];
                prev = n;
            }
            free(regs);
            hll_free(s);
        }
        for (unsigned j = 0; j < 8; ++j) {
            if (j) for (int k = 0; k < 2; ++k) elapsed[j][k] += elapsed[j-1][k];
            printf("%u %u %.4f %.4f", p, points[j], 100*sqrt(err[j][0]/SEEDS),
                   100*sqrt(err[j][1]/SEEDS));
            if (points[j] >= 10000)
                printf(" %.2f %.2f", SEEDS*points[j]/1e6/elapsed[j][0],
                       SEEDS*points[j]/1e6/elapsed[j][1]);
            puts("");
            assert(sqrt(err[j][1]/SEEDS) < 1.7/sqrt(m));
        }
        fflush(stdout);
    }
}

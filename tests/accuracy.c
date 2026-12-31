#include "../hll.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static uint32_t state = 42;
static unsigned draw(unsigned bound)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state % bound;
}

int main(void)
{
    double sum = 0, unions = 0;
    for (unsigned group = 0; group < 2; ++group) {
        unsigned covered = 0;
        double variance = 0, errors = 0, relative = 0;
        for (unsigned trial = 0; trial < 128; ++trial) {
            unsigned x = 40000 + draw(50000), y = 40000 + draw(50000);
            unsigned smaller = x < y ? x : y;
            unsigned shared = group ? smaller/4 + draw(smaller/2) : 1 + draw(smaller/100);
            unsigned total = x + y - shared;
            uint64_t seed = draw(UINT32_MAX);
            hll *a = hll_create(12, seed), *b = hll_create(12, seed);
            /* Disjoint ID ranges give exact counts without another estimator. */
            for (uint64_t i = 0; i < total; ++i) {
                uint64_t key = ((uint64_t)(trial + 128*group) << 32) | i;
                if (i < x) assert(hll_add(a, &key, sizeof key));
                if (i >= x-shared) assert(hll_add(b, &key, sizeof key));
            }
            double ea = hll_estimate(a), eb = hll_estimate(b);
            sum += pow(ea/x - 1, 2) + pow(eb/y - 1, 2);
            double se = hll_intersection_se(a, b);
            hll_comparison r;
            assert(hll_compare(a, b, &r));
            assert(hll_merge(a, b));
            double u = hll_estimate(a);
            unions += pow(u/total - 1, 2);
            double raw = ea + eb - u;
            variance += se*se;
            errors += pow(raw-shared, 2);
            relative += fabs(r.intersection - shared) / shared;
            covered += fabs(r.intersection - shared) <= 1.96 * se;
            hll_free(a);
            hll_free(b);
        }
        printf("%s overlap: raw RMSE %.1f, RMS SE %.1f, coverage %u/128, mean absolute relative error %.1f%%\n",
               group ? "25-75%" : "<=1%", sqrt(errors/128), sqrt(variance/128),
               covered, 100*relative/128);
        assert(covered >= 110 && fabs(sqrt(errors/variance)-1) < 0.30);
    }
    double rms = sqrt(sum/512), urms = sqrt(unions/256);
    printf("Individual RMS %.3f%%, union RMS %.3f%%, theory %.3f%%\n",
           100*rms, 100*urms, 104./64);
    assert(fabs(rms/(1.04/64) - 1) < 0.15 && fabs(urms/(1.04/64) - 1) < 0.2);
}

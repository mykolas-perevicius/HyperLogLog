#include "../counters.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(rank32(0, 7) == 26 && rank32(128, 7) == 1);
    for (unsigned p = 6; p <= 10; p += 2) {
        unsigned m = 1u << p;
        for (unsigned seed = 1; seed <= 512; ++seed) {
            uint32_t bits[256] = {0};
            uint8_t regs[1024] = {0}, c = 0;
            unsigned coin = 0;
            for (unsigned i = 0; i <= 32768; ++i) {
                if (i) {
                    uint32_t h = hash32(i, seed);
                    fm_add(bits, p - 2, h);
                    reg_add(regs, p, h);
                    coin = coin_step(coin, i, seed);
                    c = (uint8_t)coin_step(c, i, seed);
                    assert(coin == c);
                }
                if (i <= 1 || i == 100 || i == 32768)
                    printf("%u %u %u %.17g %.17g %.17g %.17g\n",
                           p, seed, i, morris(c), fm_est(bits, m/4),
                           reg_est(regs, m, 0), reg_est(regs, m, 1));
            }
        }
    }
}

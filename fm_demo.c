#include "demo.h"

static uint32_t bits[32];

static void add(uint32_t i)
{
    fm_add(bits, 5, hash32(i, 1));
}

static double estimate(void)
{
    return fm_est(bits, 32);
}

int main(void)
{
    return demo("Flajolet–Martin (PCSA)", sizeof(bits), 1000000, add, estimate);
}

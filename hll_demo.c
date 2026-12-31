#include "demo.h"

static uint8_t regs[1024];

static void add(uint32_t i)
{
    reg_add(regs, 10, hash32(i, 1));
}

static double estimate(void)
{
    return reg_est(regs, 1024, 1);
}

int main(void)
{
    return demo("HyperLogLog", sizeof(regs), 20000000, add, estimate);
}

#include "demo.h"

static uint8_t regs[128];

static void add(uint32_t i)
{
    reg_add(regs, 7, hash32(i, 1));
}

static double estimate(void)
{
    return reg_est(regs, 128, 0);
}

int main(void)
{
    return demo("LogLog", sizeof(regs), 1000000, add, estimate);
}

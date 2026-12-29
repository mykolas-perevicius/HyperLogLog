#include "demo.h"

static uint8_t c;

static void add(uint32_t i)
{
    if (c < UINT8_MAX) c = (uint8_t)coin_step(c, i, 1);
}

static double estimate(void)
{
    return morris(c);
}

int main(void)
{
    return demo("Morris", sizeof(c), 1000000, add, estimate);
}

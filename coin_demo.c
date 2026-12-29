#include "demo.h"

static unsigned c;

static void add(uint32_t i)
{
    c = coin_step(c, i, 1);
}

static double estimate(void)
{
    return morris(c);
}

int main(void)
{
    return demo("Geometric coin", sizeof(c), 1000000, add, estimate);
}

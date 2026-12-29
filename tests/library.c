#include "../hll.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void equal(const hll *a, const hll *b)
{
    uint8_t x[HLL_MAX_SIZE], y[HLL_MAX_SIZE];
    size_t len = hll_size(a);
    assert(hll_save(a, x, len) && hll_save(b, y, len));
    assert(!memcmp(x, y, len));
    assert(hll_estimate(a) == hll_estimate(b));
}

static void halves(unsigned p, unsigned n, uint64_t seed)
{
    hll *all = hll_create(p, seed), *left = hll_create(p, seed);
    hll *right = hll_create(p, seed);
    assert(all && left && right && hll_estimate(all) == 0);
    for (unsigned i = 0; i < n; ++i) {
        assert(hll_add(all, &i, sizeof i));
        assert(hll_add(i < n/2 ? left : right, &i, sizeof i));
    }
    uint8_t image[HLL_MAX_SIZE];
    size_t len = hll_size(left);
    assert(hll_save(left, image, len));
    hll *copy = hll_load(image, len);
    assert(copy);
    equal(copy, left);
    assert(hll_merge(copy, right));
    equal(copy, all);
    assert(hll_merge(copy, right) && hll_merge(copy, copy));
    equal(copy, all);
    hll_free(copy);
    hll_free(left);
    hll_free(right);
    hll_free(all);
}

static uint32_t random_word(void)
{
    static uint32_t x = 1234;
    x ^= x << 13;
    x ^= x >> 17;
    return x ^= x << 5;
}

/* Recompute checksums for some mutations to exercise rank validation. */
static void repair(uint8_t *b, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n-4; ++i) h = (h ^ b[i]) * 16777619u;
    for (unsigned i = 0; i < 4; ++i) b[n-4+i] = (uint8_t)(h >> (8*i));
}

static void fuzz(void)
{
    uint8_t good[512], buf[512];
    hll *s = hll_create(8, 0);
    size_t n = hll_size(s);
    for (unsigned i = 0; i < 700; ++i) assert(hll_add(s, &i, sizeof i));
    assert(hll_save(s, good, n));
    assert(!hll_save(s, good, n-1));
    for (size_t i = 0; i < n; ++i) assert(!hll_load(good, i));
    assert(!hll_load(good, n+1));
    for (unsigned trial = 0; trial < 50000; ++trial) {
        memcpy(buf, good, n);
        size_t len = n;
        switch (trial % 4) {
        case 0:
            buf[random_word() % n] ^= 1u << (random_word() % 8);
            assert(!hll_load(buf, n));
            continue;
        case 1:
            len = random_word() % sizeof buf;
            for (size_t i = 0; i < len; ++i) buf[i] = (uint8_t)random_word();
            break;
        case 2:
            buf[13 + random_word()%256] = 58 + random_word()%198;
            repair(buf, n);
            assert(!hll_load(buf, n));
            continue;
        default:
            for (unsigned i = 0; i < 6; ++i)
                buf[13 + random_word()%256] = (uint8_t)(random_word()%58);
            repair(buf, n);
        }
        hll *loaded = hll_load(buf, len);
        if (loaded) {
            assert(isfinite(hll_estimate(loaded)));
            assert(hll_save(loaded, buf, len));
            hll_free(loaded);
        }
    }
    hll_free(s);
}

int main(void)
{
    assert(!hll_create(5, 0) && !hll_create(17, 1));
    hll *a = hll_create(12, 0), *b = hll_create(12, 1), *c = hll_create(8, 0);
    assert(!hll_merge(a, b) && !hll_merge(a, c));
    assert(hll_add(a, NULL, 0) && !hll_add(a, NULL, 1));
    assert(fabs(hll_estimate(a)-1) < 0.001);
    hll_free(a);
    hll_free(b);
    hll_free(c);
    for (unsigned p = 6; p <= 16; ++p) {
        unsigned sizes[] = {0, 1, 7, 17, 100, 800, 1200, 10000};
        for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i)
            halves(p, sizes[i], UINT64_MAX-i);
    }
    halves(12, 10000000, 42);
    fuzz();
    puts("Merge, persistence and 50,000 loader mutations passed");
}

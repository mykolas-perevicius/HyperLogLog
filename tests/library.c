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

static void fixture(void)
{
    /* Produced by 0f4ed23. Never regenerate this file as part of the test. */
    uint8_t image[82];
    FILE *fp = fopen("tests/fixtures/v1.hll", "rb");
    assert(fp);
    size_t n = fread(image, 1, sizeof image, fp);
    assert(!ferror(fp) && n == 81);
    fclose(fp);
    hll *loaded = hll_load(image, n);
    assert(loaded);
    hll *fresh = hll_create(6, UINT64_C(0x0123456789abcdef));
    const char *keys[] = {"", "alpha", "beta", "a\0b", "alpha", "gamma",
                          "delta", "epsilon", "zeta", "eta", "theta"};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; ++i)
        assert(hll_add(fresh, keys[i], i == 3 ? 3 : strlen(keys[i])));
    equal(fresh, loaded);
    uint8_t roundtrip[81];
    assert(hll_save(fresh, roundtrip, n) && !memcmp(roundtrip, image, n));
    assert(hll_add(fresh, "next", 4) && hll_add(loaded, "next", 4));
    equal(fresh, loaded);
    image[3] = '2';
    repair(image, n);
    assert(!hll_load(image, n));
    hll_free(loaded);
    hll_free(fresh);
}

static void comparisons(void)
{
    hll *a = hll_create(12, 1), *b = hll_create(12, 1);
    hll_comparison r, reverse;
    assert(hll_compare(a, b, &r) && r.intersection == 0 && r.a_only == 0);
    for (uint32_t i = 0; i < 10000; ++i) assert(hll_add(a, &i, sizeof i));
    double original = hll_estimate(a);
    assert(hll_compare(a, b, &r) && r.a_only == original && r.b_only == 0);
    assert(hll_compare(a, a, &r) && r.intersection == original);
    assert(r.a_only == 0 && r.b_only == 0 && r.a_only_uncertain);
    for (uint32_t i = 10000; i < 15000; ++i) assert(hll_add(b, &i, sizeof i));
    assert(hll_compare(a, b, &r) && r.intersection_uncertain);
    for (uint32_t i = 9990; i < 10000; ++i) assert(hll_add(b, &i, sizeof i));
    assert(hll_compare(a, b, &r) && r.intersection_uncertain);
    for (uint32_t i = 6000; i < 9990; ++i) assert(hll_add(b, &i, sizeof i));
    assert(hll_compare(a, b, &r) && !r.intersection_uncertain);
    assert(fabs(r.intersection - 4000) < 900 && fabs(r.a_only - 6000) < 900);
    assert(fabs(r.b_only - 5000) < 900 && hll_estimate(a) == original);
    assert(hll_compare(b, a, &reverse) && reverse.a_only == r.b_only);
    assert(reverse.b_only == r.a_only && reverse.intersection == r.intersection);
    assert(!hll_compare(a, b, NULL));
    hll_free(a);
    hll_free(b);
}

int main(void)
{
    fixture();
    comparisons();
    assert(!hll_create(5, 0) && !hll_create(17, 1));
    hll *a = hll_create(12, 0), *b = hll_create(12, 1), *c = hll_create(8, 0);
    hll_comparison unchanged = {0};
    unchanged.intersection = 7;
    assert(!hll_compare(a, b, &unchanged) && !hll_compare(a, c, &unchanged));
    assert(unchanged.intersection == 7);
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

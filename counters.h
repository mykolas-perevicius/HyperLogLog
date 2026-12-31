#ifndef COUNTERS_H
#define COUNTERS_H
#include <math.h>
#include <stdint.h>

/* MurmurHash3 finalizer. Unsigned wraparound matches JS Math.imul. */
static inline uint32_t hash32(uint32_t key, uint32_t seed)
{
    uint32_t h = key * UINT32_C(0x9e3779b9) + seed;
    h = (h ^ (h >> 16)) * UINT32_C(0x85ebca6b);
    h = (h ^ (h >> 13)) * UINT32_C(0xc2b2ae35);
    return h ^ (h >> 16);
}

/* One-based position, including the sentinel after the last available bit. */
static inline unsigned rank32(uint32_t h, unsigned p)
{
    unsigned r = 1;
    h >>= p;
    while (r <= 32 - p && !(h & 1)) {
        ++r;
        h >>= 1;
    }
    return r;
}

static inline unsigned coin_step(unsigned c, uint32_t event, uint32_t seed)
{
    /* Use fresh bits if a long run exhausts the first word. */
    unsigned remaining = c;
    while (remaining > 32) {
        if (hash32(event, seed)) return c;
        seed += 32;
        remaining -= 32;
    }
    return c + (rank32(hash32(event, seed), 0) > remaining);
}

static inline double morris(unsigned c) { return ldexp(1., (int)c) - 1; }

/* FM with stochastic averaging (PCSA), p >= 1. */
static inline void fm_add(uint32_t *bits, unsigned p, uint32_t h)
{
    bits[h & ((1u << p) - 1)] |= UINT32_C(1) << (rank32(h, p) - 1);
}

static inline double fm_est(const uint32_t *bits, unsigned m)
{
    unsigned sum = 0, empty = 0;
    for (unsigned j = 0; j < m; ++j) {
        sum += rank32(~bits[j], 0) - 1;
        empty += bits[j] == 0;
    }
    if (empty && empty * 10 >= m) return m * log((double)m / empty);
    return m * exp2((double)sum / m) / 0.77351;
}

static inline void reg_add(uint8_t *regs, unsigned p, uint32_t h)
{
    unsigned j = h & ((1u << p) - 1);
    unsigned r = rank32(h, p);
    if (r > regs[j]) regs[j] = (uint8_t)r;
}

/* m >= 64. LogLog takes a geometric mean, HLL a harmonic mean. */
static inline double reg_est(const uint8_t *regs, unsigned m, int harmonic)
{
    double sum = 0;
    unsigned empty = 0;
    for (unsigned j = 0; j < m; ++j) {
        sum += harmonic ? ldexp(1., -regs[j]) : regs[j];
        empty += regs[j] == 0;
    }
    double alpha = m == 64 ? 0.709 : 0.7213 / (1 + 1.079 / m);
    double raw = harmonic ? alpha * m * m / sum : 0.39701 * m * exp2(sum / m);
    return empty && raw <= 2.5 * m ? m * log((double)m / empty) : raw;
}
#endif

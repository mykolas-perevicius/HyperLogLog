#include "hll.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct hll {
    uint64_t seed;
    unsigned p, used, capacity;
    uint32_t *pairs; /* sorted (index << 8) | rank */
    uint8_t *dense;
};

hll *hll_create(unsigned p, uint64_t seed)
{
    if (p < 6 || p > 16) return NULL;
    hll *s = calloc(1, sizeof *s);
    if (s) {
        s->p = p;
        s->seed = seed;
    }
    return s;
}

void hll_free(hll *s)
{
    if (!s) return;
    free(s->dense);
    free(s->pairs);
    free(s);
}

static bool expand(hll *s)
{
    unsigned m = 1u << s->p;
    uint8_t *r = calloc(m, 1);
    if (!r) return false;
    for (unsigned i = 0; i < s->used; ++i)
        r[s->pairs[i] >> 8] = (uint8_t)s->pairs[i];
    free(s->pairs);
    s->pairs = NULL;
    s->dense = r;
    return true;
}

static bool update(hll *s, unsigned index, uint8_t rank)
{
    if (s->dense) {
        if (s->dense[index] < rank) s->dense[index] = rank;
        return true;
    }
    unsigned lo = 0, hi = s->used;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if ((s->pairs[mid] >> 8) < index) lo = mid + 1;
        else hi = mid;
    }
    uint32_t pair = (index << 8) | rank;
    if (lo < s->used && (s->pairs[lo] >> 8) == index) {
        if (pair > s->pairs[lo]) s->pairs[lo] = pair;
        return true;
    }
    if (s->used == s->capacity) {
        unsigned cap = s->capacity ? 2 * s->capacity : 8;
        /* Bound insertion costs even at high precision. */
        if (cap > 512 || cap * sizeof(pair) >= ((size_t)1 << s->p)) {
            if (!expand(s)) return false;
            s->dense[index] = rank;
            return true;
        }
        uint32_t *tmp = realloc(s->pairs, cap * sizeof(pair));
        if (!tmp) return false;
        s->pairs = tmp;
        s->capacity = cap;
    }
    memmove(s->pairs + lo + 1, s->pairs + lo, (s->used - lo) * sizeof(pair));
    s->pairs[lo] = pair;
    ++s->used;
    return true;
}

/* FNV-1a with a SplitMix64 finalizer to diffuse the low bucket bits. */
bool hll_add(hll *s, const void *key, size_t len)
{
    const uint8_t *bytes = key;
    if (!s || (!key && len)) return false;
    uint64_t h = HLL_FNV_START;
    for (size_t i = 0; i < len; ++i)
        h = hll_byte(h, bytes[i]);
    return hll_add_fnv(s, h);
}

bool hll_add_fnv(hll *s, uint64_t h)
{
    if (!s) return false;
    h ^= s->seed * UINT64_C(0x9e3779b97f4a7c15);
    h = (h ^ (h >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    h = (h ^ (h >> 27)) * UINT64_C(0x94d049bb133111eb);
    h ^= h >> 31;
    unsigned index = h & ((1u << s->p) - 1);
    h >>= s->p;
    uint8_t rank = 1;
    if (!h) rank = (uint8_t)(65 - s->p);
    else while (!(h & 1)) {
        ++rank;
        h >>= 1;
    }
    return update(s, index, rank);
}

bool hll_merge(hll *dst, const hll *src)
{
    if (!dst || !src || dst->p != src->p || dst->seed != src->seed) return false;
    if (dst == src) return true;
    if (src->dense) {
        if (!dst->dense && !expand(dst)) return false;
        for (unsigned i = 0; i < (1u << src->p); ++i)
            if (src->dense[i] > dst->dense[i]) dst->dense[i] = src->dense[i];
    } else {
        for (unsigned i = 0; i < src->used; ++i)
            if (!update(dst, src->pairs[i] >> 8, (uint8_t)src->pairs[i])) return false;
    }
    return true;
}

/* Ertl (2017), improved raw estimator. Sigma restores the contribution
   below rank one, tau accounts for hashes with no remaining one bit. */
static double sigma(double x)
{
    if (x == 1) return INFINITY;
    double z = x, old, weight = 1;
    do {
        x *= x;
        old = z;
        z += x * weight;
        weight *= 2;
    } while (old != z);
    return z;
}

static double tau(double x)
{
    if (x == 0 || x == 1) return 0;
    double z = 1 - x, old, weight = 1;
    do {
        x = sqrt(x);
        weight *= 0.5;
        old = z;
        z -= weight * (1 - x) * (1 - x);
    } while (old != z);
    return z / 3;
}

static double histogram(const unsigned *count, unsigned m, unsigned q)
{
    double z = m * tau(1 - (double)count[q + 1] / m);
    for (unsigned k = q; k; --k) z = (z + count[k]) * 0.5;
    z += m * sigma((double)count[0] / m);
    return z == 0 ? INFINITY : (double)m * m / (2 * log(2.) * z);
}

double hll_estimate(const hll *s)
{
    unsigned count[61] = {0}, m = 1u << s->p, q = 64 - s->p;
    if (s->dense) {
        for (unsigned i = 0; i < m; ++i) ++count[s->dense[i]];
    } else {
        count[0] = m - s->used;
        for (unsigned i = 0; i < s->used; ++i) ++count[(uint8_t)s->pairs[i]];
    }
    return histogram(count, m, q);
}

/* Delete the same bucket group from each sketch, preserving covariance.
   Scale each remaining histogram back to the original bucket count. */
static void leave_out(const hll *s, double values[64], int sign)
{
    unsigned count[64][61] = {{0}}, total[61] = {0};
    unsigned m = 1u << s->p, n = m - m/64;
    for (unsigned g = 0; g < 64; ++g) count[g][0] = m/64;
    for (unsigned i = 0; i < (s->dense ? m : s->used); ++i) {
        unsigned j = s->dense ? i : s->pairs[i] >> 8;
        unsigned r = s->dense ? s->dense[i] : (uint8_t)s->pairs[i];
        --count[j % 64][0];
        ++count[j % 64][r];
    }
    for (unsigned g = 0; g < 64; ++g)
        for (unsigned k = 0; k <= 65 - s->p; ++k) total[k] += count[g][k];
    for (unsigned g = 0; g < 64; ++g) {
        for (unsigned k = 0; k <= 65 - s->p; ++k) count[g][k] = total[k] - count[g][k];
        values[g] += sign * histogram(count[g], n, 64 - s->p) * m / n;
    }
}

double hll_intersection_se(const hll *a, const hll *b)
{
    if (!a || !b || a->seed != b->seed || a->p != b->p) return NAN;
    hll *both = hll_create(a->p, a->seed);
    if (!both || !hll_merge(both, a) || !hll_merge(both, b)) {
        hll_free(both);
        return NAN;
    }
    double values[64] = {0}, mean = 0, ss = 0;
    leave_out(a, values, 1);
    leave_out(b, values, 1);
    leave_out(both, values, -1);
    hll_free(both);
    for (unsigned i = 0; i < 64; ++i) mean += values[i] / 64;
    for (unsigned i = 0; i < 64; ++i) ss += (values[i] - mean) * (values[i] - mean);
    return sqrt(ss * 63 / 64);
}

bool hll_compare(const hll *a, const hll *b, hll_comparison *out)
{
    if (!a || !b || !out || a->seed != b->seed || a->p != b->p) return false;
    hll *both = hll_create(a->p, a->seed);
    if (!both || !hll_merge(both, a) || !hll_merge(both, b)) {
        hll_free(both);
        return false;
    }
    double u = hll_estimate(both);
    hll_free(both);
    double x = hll_estimate(a), y = hll_estimate(b);
    if (!isfinite(u) || !isfinite(x) || !isfinite(y)) return false;

    /* Constrain the union so subtraction cannot yield negative counts.
       Use differences first to avoid cancellation for identical inputs. */
    u = fmin(x + y, fmax(u, fmax(x, y)));
    out->a_only = u - y;
    out->b_only = u - x;
    out->intersection = fmax(0, fmin(x, y) - (u - fmax(x, y)));

    /* Twice the sum of the typical absolute errors of each operand.
       These estimates are correlated, so this is only a warning scale. */
    double factor = 2 * 1.04 / sqrt((double)(1u << a->p));
    out->intersection_uncertain = out->intersection < factor * (x + y + u);
    out->a_only_uncertain = out->a_only < factor * (u + y);
    out->b_only_uncertain = out->b_only < factor * (u + x);
    return true;
}

size_t hll_size(const hll *s) { return 17 + (1u << s->p); }

/* HLL1 | p | 8 seed bytes | m ranks | 4 checksum bytes, little endian.
   FNV checksum detects accidents, not deliberate modifications. */
static uint32_t checksum(const uint8_t *b, size_t n)
{
    uint32_t sum = UINT32_C(2166136261);
    for (size_t i = 0; i < n; ++i) sum = (sum ^ b[i]) * UINT32_C(16777619);
    return sum;
}

bool hll_save(const hll *s, void *image, size_t len)
{
    if (!s || !image || len != hll_size(s)) return false;
    uint8_t *b = image;
    memcpy(b, "HLL1", 4);
    b[4] = (uint8_t)s->p;
    for (unsigned i = 0; i < 8; ++i) b[5+i] = (uint8_t)(s->seed >> (8*i));
    if (s->dense) memcpy(b + 13, s->dense, len - 17);
    else {
        memset(b + 13, 0, len - 17);
        for (unsigned i = 0; i < s->used; ++i)
            b[13 + (s->pairs[i] >> 8)] = (uint8_t)s->pairs[i];
    }
    uint32_t sum = checksum(b, len - 4);
    for (unsigned i = 0; i < 4; ++i) b[len-4+i] = (uint8_t)(sum >> (8*i));
    return true;
}

hll *hll_load(const void *image, size_t len)
{
    const uint8_t *b = image;
    if (!b || len < 17 || memcmp(b, "HLL1", 4)) return NULL;
    unsigned p = b[4];
    if (p < 6 || p > 16 || len != 17 + (1u << p)) return NULL;
    uint32_t sum = checksum(b, len - 4);
    for (unsigned i = 0; i < 4; ++i)
        if (b[len-4+i] != (uint8_t)(sum >> (8*i))) return NULL;
    uint64_t seed = 0;
    for (unsigned i = 0; i < 8; ++i) seed |= (uint64_t)b[5+i] << (8*i);
    hll *s = hll_create(p, seed);
    if (!s) return NULL;
    for (unsigned i = 0; i < (1u << p); ++i) {
        uint8_t r = b[13+i];
        if (r > 65 - p || (r && !update(s, i, r))) {
            hll_free(s);
            return NULL;
        }
    }
    return s;
}

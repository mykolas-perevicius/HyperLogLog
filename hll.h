#ifndef HLL_H
#define HLL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct hll hll;

/* p = 6..16. Creation and load return NULL on failure. Caller owns the result. */
hll *hll_create(unsigned p, uint64_t seed);
void hll_free(hll *s);

/* Keys are byte strings, including empty strings. No key is retained.
   Check false for allocation failure or mismatched precision/seed. */
bool hll_add(hll *s, const void *key, size_t len);
/* Stream a key by updating FNV-1a one byte at a time, then commit it. */
#define HLL_FNV_START UINT64_C(14695981039346656037)
static inline uint64_t hll_byte(uint64_t state, uint8_t byte)
{
    return (state ^ byte) * UINT64_C(1099511628211);
}
bool hll_add_fnv(hll *s, uint64_t state);
double hll_estimate(const hll *s);
bool hll_merge(hll *dst, const hll *src);

/* Inclusion-exclusion can lose most significant digits for small results.
   The flags are heuristic warnings, not confidence intervals. */
typedef struct {
    double intersection, a_only, b_only;
    bool intersection_uncertain, a_only_uncertain, b_only_uncertain;
} hll_comparison;

/* Neither input is modified. On failure (incompatible sketches, saturation,
   allocation or invalid argument), return false and leave out untouched. */
bool hll_compare(const hll *a, const hll *b, hll_comparison *out);

/* Paired jackknife standard error of raw A+B-union. NAN on failure. */
double hll_intersection_se(const hll *a, const hll *b);

/* Canonical versioned image, independent of host byte order and storage mode.
   Pass exactly hll_size(s) bytes to save. Load copies and validates the image. */
#define HLL_MAX_SIZE (17u + 65536u)
size_t hll_size(const hll *s);
bool hll_save(const hll *s, void *image, size_t len);
hll *hll_load(const void *image, size_t len);

#ifdef __cplusplus
}
#endif
#endif

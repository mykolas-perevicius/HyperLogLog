#ifndef HLL_H
#define HLL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct hll hll;

/* p = 6..16. Creation and load return NULL on failure. Caller owns the result. */
hll *hll_create(unsigned p, uint64_t seed);
void hll_free(hll *s);

/* Keys are byte strings, including empty strings. No key is retained.
   Check false for allocation failure or mismatched precision/seed. */
bool hll_add(hll *s, const void *key, size_t len);
double hll_estimate(const hll *s);
bool hll_merge(hll *dst, const hll *src);

/* Canonical versioned image, independent of host byte order and storage mode.
   Pass exactly hll_size(s) bytes to save. Load copies and validates the image. */
#define HLL_MAX_SIZE (17u + 65536u)
size_t hll_size(const hll *s);
bool hll_save(const hll *s, void *image, size_t len);
hll *hll_load(const void *image, size_t len);

#endif

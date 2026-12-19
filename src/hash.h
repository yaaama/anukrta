#ifndef AK_HASH_H
#define AK_HASH_H

#include <stdint.h>

#include "util.h"

/* Size of DCT matrix */
#define AK_PHASH_INPUT_SIZE 32
/* Number of pixels in input matrix */
#define AK_PHASH_TOTAL_PIXELS (AK_PHASH_INPUT_SIZE * AK_PHASH_INPUT_SIZE)

uint64_t ak_dct_hash(const uint8_t *restrict input_pixels) AK_HOT_FUNC AK_PURE AK_NONNULL_ALL;

uint64_t ak_avg_hash(const uint8_t *input_pixels) AK_PURE AK_NONNULL_ALL;

#endif  // AK_HASH_H

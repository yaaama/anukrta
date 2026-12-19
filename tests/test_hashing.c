#include <criterion/criterion.h>
#include <criterion/new/assert.h>
#include <stdint.h>
#include <string.h>

#include "../src/hash.h"
#include "../src/util.h"

#define IMG_MATRIX_LEN 1024

static void make_gradient (uint8_t *pixels, uint8_t offset) {
  for (size_t y = 0; y < AK_PHASH_INPUT_SIZE; y++) {
    for (size_t x = 0; x < AK_PHASH_INPUT_SIZE; x++) {
      pixels[(y * AK_PHASH_INPUT_SIZE) + x] = (uint8_t) (offset + ((x + y) % 16));
    }
  }
}

Test (hashing, dct_flat_values) {
  uint8_t zero_value[IMG_MATRIX_LEN] = {0};
  uint8_t one_value[IMG_MATRIX_LEN];
  uint8_t onehundred_value[IMG_MATRIX_LEN];
  memset(one_value, 1, sizeof(one_value));
  memset(onehundred_value, 100, sizeof(onehundred_value));

  uint64_t zero_hash_result = ak_dct_hash(zero_value);
  uint64_t one_hash_result = ak_dct_hash(one_value);
  uint64_t onehundred_hash_result = ak_dct_hash(onehundred_value);

  cr_assert(eq(u64, zero_hash_result, 0));
  cr_assert(eq(u64, one_hash_result, 0));
  cr_assert(eq(u64, onehundred_hash_result, 0));
}

Test (hashing, dct_is_deterministic) {
  uint8_t pixels[IMG_MATRIX_LEN];
  make_gradient(pixels, 20);

  uint64_t first = ak_dct_hash(pixels);
  uint64_t second = ak_dct_hash(pixels);
  cr_assert(eq(u64, first, second));
}

Test (hashing, dct_ignores_a_constant_brightness_shift) {
  uint8_t original[IMG_MATRIX_LEN];
  uint8_t brighter[IMG_MATRIX_LEN];
  make_gradient(original, 20);
  make_gradient(brighter, 60);

  cr_assert(eq(u64, ak_dct_hash(original), ak_dct_hash(brighter)));
}

Test (hashing, dct_distinguishes_different_patterns) {
  uint8_t gradient[IMG_MATRIX_LEN];
  uint8_t checkerboard[IMG_MATRIX_LEN];
  make_gradient(gradient, 20);

  for (size_t y = 0; y < AK_PHASH_INPUT_SIZE; y++) {
    for (size_t x = 0; x < AK_PHASH_INPUT_SIZE; x++) {
      checkerboard[(y * AK_PHASH_INPUT_SIZE) + x] = ((x + y) % 2) ? 180 : 20;
    }
  }

  cr_assert(ne(u64, ak_dct_hash(gradient), ak_dct_hash(checkerboard)));
}

Test (hashing, avg_flat_values) {
  uint8_t zero_value[IMG_MATRIX_LEN] = {0};
  uint8_t one_value[IMG_MATRIX_LEN];
  uint8_t onehundred_value[IMG_MATRIX_LEN];
  memset(one_value, 1, sizeof(one_value));
  memset(onehundred_value, 100, sizeof(onehundred_value));

  uint64_t zero_hash_result = ak_avg_hash(zero_value);
  uint64_t one_hash_result = ak_avg_hash(one_value);
  uint64_t onehundred_hash_result = ak_avg_hash(onehundred_value);

  cr_assert(eq(u64, zero_hash_result, 0));
  cr_assert(eq(u64, one_hash_result, 0));
  cr_assert(eq(u64, onehundred_hash_result, 0));
}

Test (hashing, avg_hash_is_deterministic) {
  uint8_t pixels[IMG_MATRIX_LEN];
  make_gradient(pixels, 20);

  uint64_t first = ak_avg_hash(pixels);
  uint64_t second = ak_avg_hash(pixels);
  cr_assert(eq(u64, first, second));
}

Test (hashing, avg_hash_ignores_a_constant_brightness_shift) {
  uint8_t original[IMG_MATRIX_LEN];
  uint8_t brighter[IMG_MATRIX_LEN];
  make_gradient(original, 20);
  make_gradient(brighter, 60);

  cr_assert(eq(u64, ak_avg_hash(original), ak_avg_hash(brighter)));
}

Test (hashing, avg_hash_distinguishes_different_patterns) {
  uint8_t gradient[IMG_MATRIX_LEN];
  uint8_t checkerboard[IMG_MATRIX_LEN];
  make_gradient(gradient, 20);

  for (size_t y = 0; y < AK_PHASH_INPUT_SIZE; y++) {
    for (size_t x = 0; x < AK_PHASH_INPUT_SIZE; x++) {
      checkerboard[(y * AK_PHASH_INPUT_SIZE) + x] = ((x + y) % 2) ? 180 : 20;
    }
  }

  cr_assert(ne(u64, ak_avg_hash(gradient), ak_avg_hash(checkerboard)));
}

Test (hashing, hamming_distances) {
  uint64_t hamming[] = {
    0x2e4d99e644b1bf0e, 0x2e4d99e644b1bf0e, 0x2e4d99e444b1bf0e,
    0x2e4d99e644b1bf0e, 0x2e4d99e444b1bf0e, 0x68141b6d97eeb979,
  };
  unsigned int hamming_answers[] = {0, 1, 31};

  for (size_t i = 0; i < AK_ARRAY_SIZE(hamming_answers); i++) {
    unsigned int distance = hamming_distance(hamming[i * 2], hamming[(i * 2) + 1]);
    cr_assert(eq(uint, distance, hamming_answers[i]));
  }
}

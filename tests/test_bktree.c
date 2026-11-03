#include <criterion/criterion.h>
#include <stdbool.h>
#include <stdint.h>

#include "defs.h"
#include "kvec.h"
#include "tree.h"
#include "util.h"

TestSuite(BK_Tree, .description = "Tests for BK-tree insertion and radius searches");

static bool vector_contains (const u64_vec *values, u64 expected) {

  kv_foreach(*values, curr) {
    if (*curr == expected) {
      return true;
    }
  }
  return false;
}

static void assert_search_matches_brute_force (bk_node *tree,
                                               const u64 *hashes,
                                               usize count,
                                               u64 query,
                                               unsigned int tolerance) {
  u64_vec results;
  kv_init(results);
  bk_tree_search(tree, query, tolerance, &results);

  usize expected_count = 0;
  for (usize i = 0; i < count; i++) {
    if (hamming_distance(query, hashes[i]) <= tolerance) {
      expected_count++;
      cr_assert(vector_contains(&results, i), "Search omitted file %zu for tolerance %u", i, tolerance);
    }
  }
  cr_assert_eq(kv_size(results), expected_count);
  kv_destroy(results);
}

static u64 next_random_u64 (u64 *state) {
  /* Deterministic xorshift64*: no platform random-number dependency. */
  u64 x = *state;
  x ^= x >> 12;
  x ^= x << 25;
  x ^= x >> 27;
  *state = x;
  return x * 0x2545F4914F6CDD1DULL;
}

Test (BK_Tree, single_node) {
  bk_node *tree = NULL;
  bk_tree_insert(&tree, 10000L, 1);
  cr_assert_not_null(tree);
  cr_assert_eq(tree->hash, 10000L);
  cr_assert_eq(tree->child_count, 0);
  cr_assert_eq(kv_size(tree->exact_dupe_file_ids), 1);
  cr_assert_eq(kv_A(tree->exact_dupe_file_ids, 0), 1);
  /* bk_tree_print_ascii(&tree); */

  bk_tree_node_free(tree);
}

Test (BK_Tree, exact_duplicates_share_a_node) {
  bk_node *tree = NULL;
  const u64 duplicate_hash = 0x2e4d99e444b1bf0eULL;
  bk_tree_insert(&tree, duplicate_hash, 1);
  bk_tree_insert(&tree, duplicate_hash, 2);
  bk_tree_insert(&tree, 0x68141b6d97eeb979ULL, 3);

  cr_assert_not_null(tree);
  cr_assert_eq(tree->hash, duplicate_hash);
  cr_assert_eq(kv_size(tree->exact_dupe_file_ids), 2);
  cr_assert(vector_contains(&tree->exact_dupe_file_ids, 1));
  cr_assert(vector_contains(&tree->exact_dupe_file_ids, 2));
  cr_assert_eq(tree->child_count, 1);

  bk_tree_node_free(tree);
}

Test (BK_Tree, empty_search_returns_no_results) {
  u64_vec results;
  kv_init(results);

  bk_tree_search(NULL, 0, 64, &results);
  cr_assert_eq(kv_size(results), 0);

  kv_destroy(results);
}

Test (BK_Tree, search_tolerance) {
  bk_node *tree = NULL;
  const u64 hashes[] = {
    0x0000000000000000ULL,
    0x0000000000000001ULL,
    0x0000000000000003ULL,
    0xFFFFFFFFFFFFFFFFULL,
  };
  for (usize i = 0; i < AK_ARRAY_SIZE(hashes); i++) {
    bk_tree_insert(&tree, hashes[i], i);
  }
  u64_vec results;
  kv_init(results);

  bk_tree_search(tree, hashes[0], 1, &results);

  cr_assert_eq(kv_size(results), 2);
  cr_assert(vector_contains(&results, 0));
  cr_assert(vector_contains(&results, 1));
  cr_assert(!vector_contains(&results, 2));
  cr_assert(!vector_contains(&results, 3));

  kv_destroy(results);
  bk_tree_node_free(tree);
}

Test (BK_Tree, zero_and_maximum_tolerances) {
  bk_node *tree = NULL;
  const u64 hashes[] = {0, 1, UINT64_MAX};
  for (usize i = 0; i < AK_ARRAY_SIZE(hashes); i++) {
    bk_tree_insert(&tree, hashes[i], i);
  }

  assert_search_matches_brute_force(tree, hashes, AK_ARRAY_SIZE(hashes), 0, 0);
  assert_search_matches_brute_force(tree, hashes, AK_ARRAY_SIZE(hashes), 0, 64);

  bk_tree_node_free(tree);
}

Test (BK_Tree, searches_match_brute_force) {
  enum {
    HASH_COUNT = 96
  };

  u64 hashes[HASH_COUNT];
  u64 random_state = 0x9E3779B97F4A7C15ULL;
  bk_node *tree = NULL;

  for (usize i = 0; i < HASH_COUNT; i++) {
    hashes[i] = next_random_u64(&random_state);
    /* Add periodic exact duplicates to exercise node file lists too. */
    if (i >= 10 && (i % 10) == 0) {
      hashes[i] = hashes[i - 1];
    }
    bk_tree_insert(&tree, hashes[i], i);
  }

  const u64 queries[] = {hashes[0], 0, UINT64_MAX, next_random_u64(&random_state)};
  const unsigned int tolerances[] = {0, 1, 8, 64};

  for (usize q = 0; q < AK_ARRAY_SIZE(queries); q++) {
    for (usize t = 0; t < AK_ARRAY_SIZE(tolerances); t++) {
      assert_search_matches_brute_force(tree, hashes, HASH_COUNT, queries[q], tolerances[t]);
    }
  }

  bk_tree_node_free(tree);
}

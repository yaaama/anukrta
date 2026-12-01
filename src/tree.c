
#include "tree.h"

#include <assert.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "kvec.h"
#include "mem.h"
#include "util.h"

bk_node *bk_tree_node_new (const uint64_t hash, const uint64_t file_id) {

  bk_node *node = xmalloc(1 * sizeof(*node));

  node->hash = hash;
  node->children = NULL;
  node->child_count = 0;
  node->child_capacity = 0;

  kv_init(node->exact_dupe_file_ids);
  kv_push(node->exact_dupe_file_ids, file_id);

  return node;
}

void bk_tree_node_free (bk_node *node) {
  if (!node) {
    return;
  }

  for (size_t i = 0; i < node->child_count; i++) {
    /* NOLINTNEXTLINE (*recursion) */
    bk_tree_node_free(node->children[i].node);
  }

  if (node->children) {
    free(node->children);
  }

  kv_destroy(node->exact_dupe_file_ids);
  free(node);
}

static void bkTree_insert_internal (bk_node *node, uint64_t hash, uint64_t file_id) {
  uint64_t node_hash = node->hash;
  unsigned int hamming_dist = hamming_distance(node_hash, hash);
  /* If this is not true, then something horrible has gone wrong. */
  AK_ASSUME(hamming_dist <= 64);
  size_t dist = (size_t) hamming_dist;

  if (!dist) {
    /* Exact match (collision). Add data to this node. */
    kv_push(node->exact_dupe_file_ids, file_id);
    return;
  }

  for (size_t i = 0; i < node->child_count; i++) {
    if (node->children[i].distance == dist) {
      /* Found child with this distance
       * Recurse down this child. */
      /* NOLINTNEXTLINE (*recursion) */
      bkTree_insert_internal(node->children[i].node, hash, file_id);
      return;
    }
  }

  /* Traverse down the tree */
  /* Edge not found. We must create a new child branch. */

  /* Check capacity and grow the array if necessary */
  if (node->child_count == node->child_capacity) {
    size_t new_cap = (node->child_capacity > 0) ? (node->child_capacity * 2) : 2;
    assert(new_cap > node->child_capacity);
    bk_child_edge *temp = xrealloc(node->children, new_cap * sizeof(bk_child_edge));
    node->children = temp;
    node->child_capacity = new_cap;
  }

  node->children[node->child_count].distance = dist;
  node->children[node->child_count].node = bk_tree_node_new(hash, file_id);
  ++node->child_count;
}

void bk_tree_insert (bk_node **tree_ptr, const uint64_t hash, const uint64_t file_id) {
  assert(tree_ptr);
  if (*tree_ptr == NULL) {
    *tree_ptr = bk_tree_node_new(hash, file_id);
    return;
  }

  bkTree_insert_internal(*tree_ptr, hash, file_id);
}

void bk_tree_search (bk_node *root, const uint64_t hash, const size_t tolerance, u64_vec *groups_out) {

  assert(tolerance <= 64);

  if (!root) {
    return;
  }

  const ptrdiff_t tol = (ptrdiff_t) tolerance;

  /* Stack for recursive bk node traversal */
  kvec_withinit_t(const bk_node *, 16) stack;
  kvi_init(stack);
  kvi_push(stack, root);

  while (kv_size(stack) > 0) {
    const bk_node *node = kv_pop(stack);
    ptrdiff_t distance = (ptrdiff_t) hamming_distance(node->hash, hash);

    AK_ASSUME(distance >= 0 && distance <= 64);

    /* Found a match */
    if (distance <= tol) {
      kv_splice(*groups_out, node->exact_dupe_file_ids);
    }

    ptrdiff_t min_search = distance - tol;
    ptrdiff_t max_search = distance + tol;

    for (size_t i = 0; i < node->child_count; i++) {
      ptrdiff_t d = (ptrdiff_t) node->children[i].distance;
      if (d >= min_search && d <= max_search) {
        kvi_push(stack, node->children[i].node);
      }
    }
  }
  kvi_destroy(stack);  // Clean up
}

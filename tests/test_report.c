#include <criterion/criterion.h>
#include <stdint.h>
#include <string.h>

#include "config.h"
#include "defs.h"
#include "explore.h"
#include "kvec.h"
#include "log.h"
#include "report.h"
#include "tree.h"
#include "util.h"

static void quiet_test_logging (void) {
  log_set_quiet(true);
}

TestSuite(Report, .description = "Tests for report generation and formatting", .init = quiet_test_logging);

static ak_file_v make_files (const char *const *paths, const u64 *sizes, usize count) {
  ak_file_v files;
  kv_init(files);

  for (usize i = 0; i < count; i++) {
    ak_file file = {
      .path = strdup(paths[i]),
      .size = sizes ? sizes[i] : 0,
      .duration_us = (i64) (i + 1) * 1000000,
    };
    kv_push(files, file);
  }
  return files;
}

static bk_node *make_tree (const ak_hash_entry *entries,
                           const AK_STATUS *statuses,
                           usize file_count,
                           usize segments) {
  bk_node *tree = NULL;

  for (usize i = 0; i < file_count; i++) {
    if (statuses[i] != AK_OK && statuses[i] != AK_STATUS_FILE_CACHED) {
      continue;
    }
    for (usize segment = 0; segment < segments; segment++) {
      bk_tree_insert(&tree, entries[(i * segments) + segment].hash, i);
    }
  }
  return tree;
}

static bool group_contains (const u64_vec *group, u64 file_id) {
  for (usize i = 0; i < kv_size(*group); i++) {
    if (kv_A(*group, i) == file_id) {
      return true;
    }
  }
  return false;
}

Test (Report, human_sizing_iec) {
  char buf[64];

  cr_assert_not_null(get_human_sizing_iec(0, buf, sizeof(buf)));
  cr_assert_str_eq(buf, "0 B");
  cr_assert_not_null(get_human_sizing_iec(500, buf, sizeof(buf)));
  cr_assert_str_eq(buf, "500 B");
  cr_assert_not_null(get_human_sizing_iec(1024, buf, sizeof(buf)));
  cr_assert_str_eq(buf, "1.00 KiB");
  cr_assert_not_null(get_human_sizing_iec(1572864, buf, sizeof(buf)));
  cr_assert_str_eq(buf, "1.50 MiB");
  cr_assert_not_null(get_human_sizing_iec(1073741824ULL, buf, sizeof(buf)));
  cr_assert_str_eq(buf, "1.00 GiB");
  cr_assert_not_null(get_human_sizing_iec(1099511627776ULL, buf, sizeof(buf)));
  cr_assert_str_eq(buf, "1.00 TiB");
}

Test (Report, human_sizing_rejects_an_undersized_buffer) {
  char buf[4];
  memset(buf, 'x', sizeof(buf));

  cr_assert_null(get_human_sizing_iec(1024, buf, sizeof(buf)));
  for (usize i = 0; i < sizeof(buf); i++) {
    cr_assert_eq(buf[i], '\0');
  }
}

Test (Report, transitive_matches_form_one_group) {
  const char *paths[] = {"v0.mp4", "v1.mp4", "v2.mp4", "unique.mp4"};
  ak_file_v files = make_files(paths, NULL, AK_ARRAY_SIZE(paths));
  AK_STATUS statuses[] = {AK_OK, AK_OK, AK_OK, AK_OK};
  ak_config config = {.segments = 1, .threshold = 2};
  ak_hash_entry entries[] = {
    {.hash = 0x0}, /* A and B differ by two bits. */
    {.hash = 0x3}, /* B and C differ by two bits. */
    {.hash = 0xF}, /* A and C differ by four bits. */
    {.hash = UINT64_MAX},
  };
  bk_node *tree = make_tree(entries, statuses, AK_ARRAY_SIZE(statuses), config.segments);

  ak_report report = ak_report_build(&files, statuses, entries, &config, tree);

  cr_assert_eq(kv_size(report.groups), 1);
  cr_assert_eq(kv_size(kv_A(report.groups, 0)), 3);
  cr_assert(group_contains(&kv_A(report.groups, 0), 0));
  cr_assert(group_contains(&kv_A(report.groups, 0), 1));
  cr_assert(group_contains(&kv_A(report.groups, 0), 2));
  cr_assert_eq(kv_size(report.unique), 1);
  cr_assert_eq(kv_A(report.unique, 0), 3);
  cr_assert_eq(kv_size(report.skipped), 0);

  ak_report_destroy(&report);
  bk_tree_node_free(tree);
  ak_file_v_destroy(&files);
}

Test (Report, duplicate_unique_and_skipped_files_are_classified) {
  const char *paths[] = {"copy-a.mp4", "copy-b.mp4", "unique.mp4", "short.mp4"};
  ak_file_v files = make_files(paths, NULL, AK_ARRAY_SIZE(paths));
  AK_STATUS statuses[] = {AK_OK, AK_STATUS_FILE_CACHED, AK_OK, AK_SKIP_SHORT_DURATION};
  ak_config config = {.segments = 1, .threshold = 0};
  ak_hash_entry entries[] = {
    {.hash = 0x1234},
    {.hash = 0x1234},
    {.hash = 0x5678},
    {.hash = 0},
  };
  bk_node *tree = make_tree(entries, statuses, AK_ARRAY_SIZE(statuses), config.segments);

  ak_report report = ak_report_build(&files, statuses, entries, &config, tree);

  cr_assert_eq(kv_size(report.groups), 1);
  cr_assert_eq(kv_size(kv_A(report.groups, 0)), 2);
  cr_assert(group_contains(&kv_A(report.groups, 0), 0));
  cr_assert(group_contains(&kv_A(report.groups, 0), 1));
  cr_assert_eq(kv_size(report.unique), 1);
  cr_assert_eq(kv_A(report.unique, 0), 2);
  cr_assert_eq(kv_size(report.skipped), 1);
  cr_assert_eq(kv_A(report.skipped, 0), 3);

  ak_report_destroy(&report);
  bk_tree_node_free(tree);
  ak_file_v_destroy(&files);
}

Test (Report, largest_file_is_elected_first) {
  const char *paths[] = {"small.mp4", "large.mp4", "medium.mp4"};
  const u64 sizes[] = {100, 300, 200};
  ak_file_v files = make_files(paths, sizes, AK_ARRAY_SIZE(paths));
  AK_STATUS statuses[] = {AK_OK, AK_OK, AK_OK};
  ak_config config = {
    .segments = 1,
    .threshold = 0,
    .best_file_strategy = AK_BEST_FILE_STRAT_LARGEST,
  };
  ak_hash_entry entries[] = {{.hash = 7}, {.hash = 7}, {.hash = 7}};
  bk_node *tree = make_tree(entries, statuses, AK_ARRAY_SIZE(statuses), config.segments);

  ak_report report = ak_report_build(&files, statuses, entries, &config, tree);

  cr_assert_eq(kv_size(report.groups), 1);
  cr_assert_eq(kv_A(kv_A(report.groups, 0), 0), 1);

  ak_report_destroy(&report);
  bk_tree_node_free(tree);
  ak_file_v_destroy(&files);
}

Test (Report, equal_file_sizes_use_path_as_tiebreaker) {
  const char *paths[] = {"middle.mp4", "z-last.mp4", "a-first.mp4"};
  const u64 sizes[] = {300, 300, 300};
  ak_file_v files = make_files(paths, sizes, AK_ARRAY_SIZE(paths));
  AK_STATUS statuses[] = {AK_OK, AK_OK, AK_OK};
  ak_config config = {
    .segments = 1,
    .threshold = 0,
    .best_file_strategy = AK_BEST_FILE_STRAT_LARGEST,
  };
  ak_hash_entry entries[] = {{.hash = 7}, {.hash = 7}, {.hash = 7}};
  bk_node *tree = make_tree(entries, statuses, AK_ARRAY_SIZE(statuses), config.segments);

  ak_report report = ak_report_build(&files, statuses, entries, &config, tree);

  cr_assert_eq(kv_size(report.groups), 1);
  cr_assert_eq(kv_A(kv_A(report.groups, 0), 0), 2);

  ak_report_destroy(&report);
  bk_tree_node_free(tree);
  ak_file_v_destroy(&files);
}

Test (Report, any_matching_segment_currently_forms_a_group) {
  const char *paths[] = {"one.mp4", "two.mp4"};
  ak_file_v files = make_files(paths, NULL, AK_ARRAY_SIZE(paths));
  AK_STATUS statuses[] = {AK_OK, AK_OK};
  ak_config config = {.segments = 2, .threshold = 0};
  ak_hash_entry entries[] = {
    {.hash = 0x0},
    {.hash = 0x0},
    {.hash = 0x0},
    {.hash = UINT64_MAX},
  };
  bk_node *tree = make_tree(entries, statuses, AK_ARRAY_SIZE(statuses), config.segments);

  /* Characterization test: update this deliberately if the matching policy
   * changes from any-segment matching to k-of-n or aggregate matching. */
  ak_report report = ak_report_build(&files, statuses, entries, &config, tree);

  cr_assert_eq(kv_size(report.groups), 1);
  cr_assert_eq(kv_size(kv_A(report.groups, 0)), 2);
  cr_assert_eq(kv_size(report.unique), 0);

  ak_report_destroy(&report);
  bk_tree_node_free(tree);
  ak_file_v_destroy(&files);
}

Test (Report, empty_input_produces_an_empty_report) {
  ak_file_v files;
  kv_init(files);
  ak_config config = {.segments = 1, .threshold = 0};

  ak_report report = ak_report_build(&files, NULL, NULL, &config, NULL);

  cr_assert_eq(kv_size(report.groups), 0);
  cr_assert_eq(kv_size(report.unique), 0);
  cr_assert_eq(kv_size(report.skipped), 0);

  ak_report_destroy(&report);
  ak_file_v_destroy(&files);
}

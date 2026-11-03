#include <criterion/criterion.h>
#include <criterion/redirect.h>
#include <stdint.h>

#include "cli.h"
#include "config.h"
#include "defs.h"
#include "explore.h"
#include "kvec.h"
#include "util.h"

TestSuite(CLI, .description = "Tests for the current command-line parser API");

#define CLI_ARGC(argv) ((int) (AK_ARRAY_SIZE(argv) - 1))

#define ASSERT_CLI_FAILS(argv)                                                                   \
  do {                                                                                           \
    ak_config config = anukrta_default_config();                                                 \
    ak_paths paths;                                                                              \
    cr_assert_eq(ak_cli_parse(CLI_ARGC(argv), argv, &config, &paths, stderr), AK_CLI_EXIT_FAIL); \
    kv_destroy(paths);                                                                           \
  } while (0)

Test (CLI, no_args_uses_defaults_and_current_directory) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *argv[] = {"anukrta", NULL};

  cr_assert_eq(ak_cli_parse(CLI_ARGC(argv), argv, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(kv_size(paths), 0);
  cr_assert(ak_flag_has(config.runtime_flags, AK_RUNTIME_FLAG_SCAN_CURR_DIR));
  cr_assert_eq(config.segments, AK_CFG_DEFAULT_SEGMENTS);
  cr_assert_eq(config.threshold, AK_CFG_DEFAULT_THRESHOLD);
  cr_assert_eq(config.skip_duration, AK_CFG_DEFAULT_SKIP_DURATION);
  cr_assert(config.thread_count > 0);

  kv_destroy(paths);
}

Test (CLI, positional_paths_after_double_dash) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *argv[] = {"anukrta", "--", "/path/to/vids", "-leading-dash.mp4", NULL};

  cr_assert_eq(ak_cli_parse(CLI_ARGC(argv), argv, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(kv_size(paths), 2);
  cr_assert_str_eq(kv_A(paths, 0), "/path/to/vids");
  cr_assert_str_eq(kv_A(paths, 1), "-leading-dash.mp4");
  cr_assert(!ak_flag_has(config.runtime_flags, AK_RUNTIME_FLAG_SCAN_CURR_DIR));

  kv_destroy(paths);
}

Test (CLI, numeric_options) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *argv[] = {
    "anukrta", "-s", "15", "-t", "30", "--threads=1", "--skip-duration=120", NULL,
  };

  cr_assert_eq(ak_cli_parse(CLI_ARGC(argv), argv, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(config.segments, 15);
  cr_assert_eq(config.threshold, 30);
  cr_assert_eq(config.thread_count, 1);
  cr_assert_eq(config.skip_duration, 120);

  kv_destroy(paths);
}

Test (CLI, numeric_boundaries) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *minimums[] = {
    "anukrta", "--segments=1", "--threshold=0", "--skip-duration=0", NULL,
  };

  cr_assert_eq(ak_cli_parse(CLI_ARGC(minimums), minimums, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(config.segments, 1);
  cr_assert_eq(config.threshold, 0);
  cr_assert_eq(config.skip_duration, 0);
  kv_destroy(paths);

  config = anukrta_default_config();
  char *maximums[] = {
    "anukrta", "--segments=20", "--threshold=64", "--skip-duration=9223372036854775806", NULL,
  };

  cr_assert_eq(ak_cli_parse(CLI_ARGC(maximums), maximums, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(config.segments, AK_MAX_VIDEO_SEGMENTS);
  cr_assert_eq(config.threshold, AK_HAMMING_MAX);
  cr_assert_eq(config.skip_duration, INT64_MAX - 1);
  kv_destroy(paths);
}

Test (CLI, invalid_numeric_options) {
  cr_redirect_stderr();

  char *segments_zero[] = {"anukrta", "--segments=0", NULL};
  char *segments_high[] = {"anukrta", "--segments=21", NULL};
  char *segments_negative[] = {"anukrta", "--segments=-1", NULL};
  char *segments_trailing[] = {"anukrta", "--segments=3frames", NULL};
  char *threshold_high[] = {"anukrta", "--threshold=65", NULL};
  char *threshold_negative[] = {"anukrta", "--threshold=-1", NULL};
  char *threads_negative[] = {"anukrta", "--threads=-1", NULL};
  char *duration_negative[] = {"anukrta", "--skip-duration=-1", NULL};

  ASSERT_CLI_FAILS(segments_zero);
  ASSERT_CLI_FAILS(segments_high);
  ASSERT_CLI_FAILS(segments_negative);
  ASSERT_CLI_FAILS(segments_trailing);
  ASSERT_CLI_FAILS(threshold_high);
  ASSERT_CLI_FAILS(threshold_negative);
  ASSERT_CLI_FAILS(threads_negative);
  ASSERT_CLI_FAILS(duration_negative);
}

Test (CLI, boolean_options_disable_flags) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *argv[] = {
    "anukrta",
    "--cache=no",
    "--progress-bar=off",
    "--detect-bars=false",
    "--detect-black=0",
    "--detect-rotation=no",
    "--print-hashes=yes",
    "--print-unique=no",
    "--human-size=off",
    "--human-time=off",
    NULL,
  };

  cr_assert_eq(ak_cli_parse(CLI_ARGC(argv), argv, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert(!ak_flag_has(config.runtime_flags, AK_RUNTIME_FLAG_CACHE));
  cr_assert(!ak_flag_has(config.runtime_flags, AK_RUNTIME_FLAG_PROGRESS_BAR));
  cr_assert(!ak_flag_has(config.detect_flags, AK_DETECT_FLAG_BARS));
  cr_assert(!ak_flag_has(config.detect_flags, AK_DETECT_FLAG_BLACK_FRAME));
  cr_assert(!ak_flag_has(config.detect_flags, AK_DETECT_FLAG_ROTATION));
  cr_assert(ak_flag_has(config.report_flags, AK_REPORT_FLAG_PRINT_HASHES));
  cr_assert(!ak_flag_has(config.report_flags, AK_REPORT_FLAG_PRINT_UNIQUE_FILES));
  cr_assert(!ak_flag_has(config.report_flags, AK_REPORT_FLAG_HUMAN_SIZE));
  cr_assert(!ak_flag_has(config.report_flags, AK_REPORT_FLAG_HUMAN_TIME));

  kv_destroy(paths);
}

Test (CLI, bare_boolean_options_enable_flags) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  config.runtime_flags &= ~(AK_RUNTIME_FLAG_CACHE | AK_RUNTIME_FLAG_PROGRESS_BAR);
  config.detect_flags = 0;
  config.report_flags = 0;

  char *argv[] = {
    "anukrta",
    "--cache",
    "--progress-bar",
    "--detect-bars",
    "--detect-black",
    "--detect-rotation",
    "--print-hashes",
    "--print-unique",
    "--human-size",
    "--human-time",
    NULL,
  };

  cr_assert_eq(ak_cli_parse(CLI_ARGC(argv), argv, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert(ak_flag_has(config.runtime_flags, AK_RUNTIME_FLAG_CACHE));
  cr_assert(ak_flag_has(config.runtime_flags, AK_RUNTIME_FLAG_PROGRESS_BAR));
  cr_assert(ak_flag_has(config.detect_flags, AK_DETECT_FLAG_BARS));
  cr_assert(ak_flag_has(config.detect_flags, AK_DETECT_FLAG_BLACK_FRAME));
  cr_assert(ak_flag_has(config.detect_flags, AK_DETECT_FLAG_ROTATION));
  cr_assert(ak_flag_has(config.report_flags, AK_REPORT_FLAG_PRINT_HASHES));
  cr_assert(ak_flag_has(config.report_flags, AK_REPORT_FLAG_PRINT_UNIQUE_FILES));
  cr_assert(ak_flag_has(config.report_flags, AK_REPORT_FLAG_HUMAN_SIZE));
  cr_assert(ak_flag_has(config.report_flags, AK_REPORT_FLAG_HUMAN_TIME));

  kv_destroy(paths);
}

Test (CLI, invalid_boolean_and_format_values) {
  cr_redirect_stderr();

  char *invalid_bool[] = {"anukrta", "--cache=maybe", NULL};
  char *invalid_format[] = {"anukrta", "--format=xml", NULL};
  ASSERT_CLI_FAILS(invalid_bool);
  ASSERT_CLI_FAILS(invalid_format);
}

Test (CLI, report_format_is_case_insensitive_and_reversible) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *json[] = {"anukrta", "--format=JSON", NULL};

  cr_assert_eq(ak_cli_parse(CLI_ARGC(json), json, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert(ak_flag_has(config.report_flags, AK_REPORT_FLAG_FMT_JSON));
  kv_destroy(paths);

  char *text[] = {"anukrta", "--format=text", NULL};
  cr_assert_eq(ak_cli_parse(CLI_ARGC(text), text, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert(!ak_flag_has(config.report_flags, AK_REPORT_FLAG_FMT_JSON));
  kv_destroy(paths);
}

Test (CLI, verbosity_stacking_explicit_values_and_cap) {
  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *stacked[] = {"anukrta", "-vvvv", NULL};

  cr_assert_eq(ak_cli_parse(CLI_ARGC(stacked), stacked, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(config.verbosity, 4);
  kv_destroy(paths);

  config = anukrta_default_config();
  char *explicit_level[] = {"anukrta", "--verbose=2", NULL};
  cr_assert_eq(ak_cli_parse(CLI_ARGC(explicit_level), explicit_level, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(config.verbosity, 2);
  kv_destroy(paths);

  config = anukrta_default_config();
  char *beyond_cap[] = {"anukrta", "-vvvvvv", NULL};
  cr_assert_eq(ak_cli_parse(CLI_ARGC(beyond_cap), beyond_cap, &config, &paths, stderr), AK_CLI_RUN);
  cr_assert_eq(config.verbosity, 4);
  kv_destroy(paths);

  cr_redirect_stderr();
  char *invalid[] = {"anukrta", "--verbose=5", NULL};
  ASSERT_CLI_FAILS(invalid);
}

Test (CLI, help_and_version_exit_successfully) {
  cr_redirect_stdout();

  ak_config config = anukrta_default_config();
  ak_paths paths;
  char *help[] = {"anukrta", "--help", NULL};
  cr_assert_eq(ak_cli_parse(CLI_ARGC(help), help, &config, &paths, stderr), AK_CLI_EXIT_OK);
  kv_destroy(paths);

  config = anukrta_default_config();
  char *version[] = {"anukrta", "--version", NULL};
  cr_assert_eq(ak_cli_parse(CLI_ARGC(version), version, &config, &paths, stderr), AK_CLI_EXIT_OK);
  kv_destroy(paths);
}

Test (CLI, malformed_options_fail) {
  cr_redirect_stderr();

  char *missing[] = {"anukrta", "-s", NULL};
  char *unknown[] = {"anukrta", "--not-an-option", NULL};
  char *abbreviated[] = {"anukrta", "--seg=3", NULL};

  ASSERT_CLI_FAILS(missing);
  ASSERT_CLI_FAILS(unknown);
  ASSERT_CLI_FAILS(abbreviated);
}

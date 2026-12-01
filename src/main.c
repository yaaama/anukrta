/**
 * @file main.c
 *
 * @brief Main file for `anukrta`.
 *
 *
 */

#include <assert.h>
#include <inttypes.h>
#include <libavutil/log.h>
#include <locale.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "cache.h"
#include "cli.h"
#include "config.h"
#include "defs.h"
#include "explore.h"
#include "kvec.h"
#include "log.h"
#include "mem.h"
#include "report.h"
#include "signals.h"
#include "term.h"
#include "tree.h"
#include "ui.h"
#include "util.h"
#include "video.h"

/**
 * Callback function for logger.
 */
static void log_lock_callback (bool lock, void *udata) {
  pthread_mutex_t *mutex = (pthread_mutex_t *) udata;
  if (lock) {
    pthread_mutex_lock(mutex);
  } else {
    pthread_mutex_unlock(mutex);
  }
}

/**
 * @brief Resolves the effective libav log level.
 *
 * `AK_AV_LOG_AUTO` mirrors the application verbosity, which is how anukrta
 * behaved before the two were decoupled. Any other value is used verbatim, so
 * libav logging can be turned up or down independently of `-v`.
 *
 * @param level The level requested on the command line.
 * @param verbosity The application verbosity. Only consulted for `AK_AV_LOG_AUTO`.
 * @return The matching `AV_LOG_*` level.
 */
static inline int ak_lav_resolve_log_level (AK_LAV_LOG_LEVEL_ENUM level, u32 verbosity) {

  /* Indexed by `AK_AV_LOG_LEVEL_ENUM` minus one; `AK_AV_LOG_AUTO` is not a
   * real libav level and is handled separately below. */
  static const int av_map[AK_LAV_LOG_LEVEL_END] = {
    [AK_LAV_LOG_QUIET] = AV_LOG_QUIET,     [AK_LAV_LOG_PANIC] = AV_LOG_PANIC,
    [AK_LAV_LOG_FATAL] = AV_LOG_FATAL,     [AK_LAV_LOG_ERROR] = AV_LOG_ERROR,
    [AK_LAV_LOG_WARNING] = AV_LOG_WARNING, [AK_LAV_LOG_INFO] = AV_LOG_INFO,
    [AK_LAV_LOG_VERBOSE] = AV_LOG_VERBOSE, [AK_LAV_LOG_DEBUG] = AV_LOG_DEBUG,
    [AK_LAV_LOG_TRACE] = AV_LOG_TRACE,
  };

  /* Legacy mapping: the libav level implied by the application verbosity. */
  static const int auto_map[] = {AV_LOG_QUIET, AV_LOG_ERROR, AV_LOG_WARNING, AV_LOG_INFO, AV_LOG_VERBOSE};

  if (level == AK_LAV_LOG_AUTO) {
    u32 safe_lvl = (verbosity < AK_ARRAY_SIZE(auto_map)) ? verbosity : 0;
    return auto_map[safe_lvl];
  }

  AK_CHECK(level > AK_LAV_LOG_AUTO && level < AK_LAV_LOG_LEVEL_END);
  return av_map[level];
}

/**
 * Setup loggers for internal logging and `libav`.
 *
 * The two are configured independently: the application log level comes from
 * the verbosity, while the libav log level comes from flag `--av-log-level`.
 *
 * @param ak_log_level Integer logging level for application.
 * @param av_log_level Requested log level for the libav libraries.
 * @param logging_mutex Mutex to pass to logger.
 */
static void ak_logging_init (u32 ak_log_level,
                             AK_LAV_LOG_LEVEL_ENUM av_log_level,
                             pthread_mutex_t *logging_mutex) {

  static const int ak_map[] = {0, LOG_ERROR, LOG_INFO, LOG_DEBUG, LOG_TRACE};

  u32 safe_lvl = (ak_log_level < AK_ARRAY_SIZE(ak_map)) ? ak_log_level : 0;

  if (safe_lvl == 0) {
    log_set_quiet(true);
  } else {
    log_set_level(ak_map[safe_lvl]);
  }
  log_set_lock(log_lock_callback, logging_mutex);

  /* Set libav logging level */
  av_log_set_level(ak_lav_resolve_log_level(av_log_level, safe_lvl));
}

/**
 * @brief Context data passed to threads.
 */
typedef struct hashing_thread_ctx {
  ak_file_v *files;            /**< Pointer to file queue that needs to be hashed. */
  ak_config *config;           /**< Pointer to program configuration. */
  ak_hash_entry *hash_entries; /**< Array of hash_entries */
  AK_STATUS *results;          /**< Array of result codes from threads. */
  ak_signals_ctx *signals;

  /** Indices of files to be processed.
   * E.g. Index 0 of this array may be '5' which means ak_file_v[5] requires processing. */
  usize *pending_indices;
  atomic_size_t pending_count; /**< Number of elements in `pending_indices`. */

  atomic_size_t current_idx;     /**< Index of file to process by thread worker. */
  atomic_size_t completed_count; /**< Count for completed files */
} hashing_thread_ctx;

/**
 * @brief Worker thread routine for hashing video files.
 *
 * @details This function runs in a loop, fetching the next available file from
 * a shared work queue using an atomic counter (`current_idx`).
 * It maps the queue index to the actual file index, calculates the correct memory offset for the
 * resulting hashes, and performs the video hashing.
 * The thread terminates automatically when the work queue is exhausted.
 *
 * @param arg Pointer to `hashing_thread_ctx` struct.
 *
 * @return Always returns NULL.
 */
static void *hash_worker_thread (void *arg) {
  hashing_thread_ctx *targs = (hashing_thread_ctx *) arg;

  const usize segments = targs->config->segments;
  enum AK_STATUS *results = targs->results;
  ak_file *files = targs->files->items;
  ak_hash_entry *hash_entries = targs->hash_entries;

  for (;;) {
    /* Get index of next file in queue */
    usize q_idx = atomic_fetch_add_explicit(&targs->current_idx, 1, memory_order_relaxed);

    /* Check if next index exceeds file count */
    if (q_idx >= atomic_load_explicit(&targs->pending_count, memory_order_relaxed)) {
      break;
    }

    /* Get actual file index from the queue index */
    usize file_idx = targs->pending_indices[q_idx];

    usize entry_offset = (file_idx * segments);

    /* Do the hashing and store return code */
    results[file_idx] =
        ak_video_hash(&files[file_idx], targs->config, targs->signals, (hash_entries + entry_offset));
    atomic_fetch_add_explicit(&targs->completed_count, 1, memory_order_relaxed);
  }

  return NULL;
}

/**
 * Shutdown callback.
 * This poisons the work queue.
 * (`q_idx >= pending_count`) will lead to exiting the hashing loop early.
 */
static void poison_hash_queue (int signo, void *userdata) {
  (void) signo;
  hashing_thread_ctx *tctx = userdata;
  /* Silence all libav output before quitting out of hashing
   * NOTE: Since ffmpeg v8.1 This is thread safe. */
  av_log_set_level(AV_LOG_QUIET);
  atomic_store(&tctx->pending_count, 0);
}

/**
 * Spawn and manage worker threads to hash pending files.
 *
 * Determines the optimal number of threads based on the number of available threads
 * and the number of pending files.
 * Initialises terminal context so we know if we are in interactive mode (TTY) or not.
 * Starts progress bar for the terminal if we are in a TTY, and then cleans it up.
 *
 * @param config Pointer to global configuration.
 * @param args Pointer to the thread context/arguments containing pending files, status tracking, and shared
 * counters.
 */
static int execute_hash_worker_threads (ak_config *config, hashing_thread_ctx *args) {

  /* Thread count should be non-zero */
  AK_CHECK(config->thread_count > 0);

  int ret = 0;
  /* Number of pending files to process.
   * If shutdown requested, this may be 0. */
  usize file_count = atomic_load_explicit(&args->pending_count, memory_order_relaxed);

  if (file_count == 0) {
    if (ak_shutdown_requested(args->signals)) {
      log_info("Shutdown requested before workers started; nothing to hash.");
      return ak_shutdown_exit_code(args->signals);
    }
    log_info("No files pending hashing.");
    return 0;
  }

  /* We should not have more threads than files to process.
   * Both operands are >= 1, so the result is definitely >= 1 */
  usize final_thread_count = MINIMUM(config->thread_count, file_count);

  log_debug("Utilising [%zu/%hhu] threads.", final_thread_count, config->thread_count);

  pthread_t *threads AK_AUTO(free) = xcalloc(final_thread_count, sizeof(*threads));

  ak_term_ctx term = {0};
  ak_ui_ctx ui = {0};
  const char progress_label_str[] = "HASHING\0";

  bool display_progress = ak_ui_should_display_progress_bar(config);
  if (!display_progress) {
    log_info("Not displaying progress bar for this run.");
  } else {
    if (ak_term_ctx_init(&term) == 0 && ak_ui_ctx_init(&term, &ui) == 0) {
      log_debug("Starting progress bar...");
      size_t total = atomic_load_explicit(&args->pending_count, memory_order_relaxed);
      ak_ui_progress_start(&ui, &args->completed_count, total, progress_label_str);
    } else {
      display_progress = false;
      log_error("Failed to initialise terminal/ui context.");
    }
  }

  int threads_made = 0;
  int threads_joined = 0;

  /* Spawn hashing worker threads */
  for (usize i = 0; i < final_thread_count; i++) {
    int success = (pthread_create(&threads[i], NULL, hash_worker_thread, args) == 0);
    threads_made += success;
    if (!success) {
      log_warn("Failed to create thread #%zu", i);
      break;
    }
  }

  if (threads_made == 0) {
    log_warn("Failed to create a single thread, exiting.");
    ret = -1;
    goto cleanup;
  }

  log_info("Spawned '%d' worker threads.", threads_made);

  /* Wait for all threads to finish */
  for (int i = 0; i < threads_made; i++) {
    int success = (pthread_join(threads[i], NULL) == 0);
    threads_joined += success;
    if (!success) {
      log_warn("Failed to join thread #%d", i);
    }
  }

  if (threads_joined == 0) {
    log_warn("Failed to join a single thread, exiting.");
    ret = -1;
    goto cleanup;
  }

  log_debug("Joined '%d' threads.", threads_joined);

cleanup:
  {
    /* Stop progress bar and clear it up */
    if (display_progress) {
      ak_ui_progress_stop(&ui);
    }
  }

  return ret;
}

/* Tries to load a single file from cache. */
static bool search_cache_for_file (ak_cache_ctx *db,
                                   usize segments_needed,
                                   ak_file *file,
                                   usize file_idx,
                                   ak_hash_entry *hash_entries) {
  u64 row_id = 0;
  i64 duration = 0;

  if (!cache_is_file_valid(db, file, &row_id, &duration)) {
    return false;
  }

  usize out_count = 0;
  usize entry_offset = (file_idx * segments_needed);

  int ret = cache_get_hashes(db, row_id, segments_needed, (hash_entries + entry_offset), &out_count);

  if ((ret != 0) || (out_count != segments_needed)) {
    return false;
  }

  file->duration_us = duration;
  return true;
}

/**
 * Main driver for program.
 *
 * We conduct most of our business logic here:
 * - Search for files and collect the files we are interested in.
 * - Check database for files that are already hashed.
 * - Retrieve cached hashes or queue newly discovered files for hashing.
 * - Spin up threads to hash pending files.
 * - Build BK Tree of the file hashes.
 * - Generate and print report of the run.
 *
 * @param config Pointer to the configuration settings.
 * @param paths  Pointer to the dynamic array of paths to scan.
 *
 * @return 0 on success, or a non-zero error code if initialization/scanning fails.
 */
static int anukrta_driver (ak_config *config, ak_paths *paths, ak_signals_ctx *signals) {

  AK_CHECK(config->segments > 0);

  /* Initialise file list */
  ak_file_v files AK_AUTO(file_v) = {0};
  kv_ensure_space(files, 64); /* start off with 64 elements */

  /* Scan path(s) and store in files queue */
  ak_explore_scan_paths(config, paths, &files);

  /* Exit early if we do not find any files */
  if (kv_size(files) == 0) {
    return AK_NO_MEDIA_FOUND;
  }
  const usize file_count = kv_size(files);
  log_info("Found `%zu` files", file_count);

  /* Handle dry run:
   * Report what would be processed. */
  if (ak_flag_has(config->runtime_flags, AK_RUNTIME_FLAG_DRYRUN)) {
    ak_report_print_dry_run(config, &files);
    return 0;
  }

  /* The total number of segments to hash = number of files * number of segments */
  const usize segments_count = (file_count * config->segments);
  log_info("Total segments to process: (%zu * %hhu) = `%zu`", file_count, config->segments, segments_count);

  /* List of hash entries (each segment has a hash entry) */
  ak_hash_entry *hash_entries AK_AUTO(free) = xcalloc(segments_count, sizeof(*hash_entries));

  /* Status of each file */
  enum AK_STATUS *file_statuses AK_AUTO(free) = xmalloc(file_count * sizeof(*file_statuses));

  /* File queue */
  usize *pending_indices AK_AUTO(free) = xcalloc(file_count, sizeof(*pending_indices));
  usize pending_count = 0;

  /* Database context, will remain NULL if caching is disabled */
  ak_cache_ctx *cache_ctx AK_AUTO(cache_ctx) = NULL;

  bool cache_enabled = ak_flag_has(config->runtime_flags, AK_RUNTIME_FLAG_CACHE);

  /* Setup sqlite3 for use if caching is enabled */
  if (cache_enabled) {
    log_debug("Initialising SQLite3 library and opening database");

    /* If we fail initialising sqlite3... */
    if (cache_init_once() != 0) {
      cache_enabled = false;
      config->runtime_flags &= ~AK_RUNTIME_FLAG_CACHE;
    } else {
      cache_ctx = cache_open_db("cache.db");
    }
  }

  /* If caching is enabled:
   * TODO Check for # of files stored in database and only run loop if > 0
   */
  if (cache_ctx) {
    log_debug("Checking database cache for already hashed files...");

    for (usize i = 0; i < file_count; i++) {

      ak_file *file = &kv_A(files, i);

      if (search_cache_for_file(cache_ctx, config->segments, file, i, hash_entries)) {
        /* If file is successfully loaded from cache mark it as so */
        file_statuses[i] = AK_STATUS_FILE_CACHED;
      } else {
        /* Else add it to our work queue */
        file_statuses[i] = AK_STATUS_FILE_PENDING;
        pending_indices[pending_count] = i;
        pending_count++;
      }
    }
  } else {
    /* If caching is enabled but cache db was not opened, then we print an error */
    if (cache_enabled) {
      log_error("Failed to open cache database! Proceeding with caching disabled.");
    }

    config->runtime_flags &= ~AK_RUNTIME_FLAG_CACHE; /* Disable cache flag */

    /* Add all files found to our work queue and set their status as PENDING */
    for (usize i = 0; i < file_count; i++) {
      pending_indices[i] = i;
      file_statuses[i] = AK_STATUS_FILE_PENDING;
    }
    pending_count = file_count;
  }

  /* Package the arguments */
  hashing_thread_ctx thread_ctx = {
    .files = &files,
    .config = config,
    .hash_entries = hash_entries,
    .results = file_statuses,
    .signals = signals,
    .pending_count = pending_count,
    .pending_indices = pending_indices,
    .current_idx = 0,
    .completed_count = 0,
  };

  /* Register the shutdown callback BEFORE the pre-spawn check below.
   * Ordering matters:
   *   - Signal arrives before registration  -> caught by the check below.
   *   - Signal arrives after registration   -> queue gets poisoned.
   */
  signals->on_shutdown_data = &thread_ctx;
  atomic_store(&signals->on_shutdown, poison_hash_queue);

  /* A signal may have arrived before the callback was registered. Nothing
   * has been hashed yet, so there is nothing new to cache, just exit. */
  if (ak_shutdown_requested(signals)) {
    atomic_store(&signals->on_shutdown, NULL);
    return ak_shutdown_exit_code(signals);
  }
  if (pending_count > 0) {
    int ret = execute_hash_worker_threads(config, &thread_ctx);
    if (ret != 0) {
      log_info("Hash workers did not return normally: %d", ret);
      return ret;
    }
  } else {
    log_info("All %zu files already exist in cache, Skipping hashing phase.", file_count);
  }
  atomic_store(&signals->on_shutdown, NULL);

  /* Interrupted mid-hash: skip the tree/report phase, but STILL sync the
   * cache - files that finished carry AK_OK and get saved, so the next run
   * resumes where this one stopped.
   * All remaining resources (files vector, hash_entries, cache_ctx) unwind via
   * their AK_AUTO destructors. */
  if (ak_shutdown_requested(signals)) {
    log_warn("Shutdown requested (signal %d). Saved completed work, exiting.",
             atomic_load(&signals->received));
    cache_sync_results_maybe(cache_ctx, config, &files, file_statuses, hash_entries);
    return ak_shutdown_exit_code(signals);
  }

  /* Cache the results (if caching enabled) */
  cache_sync_results_maybe(cache_ctx, config, &files, file_statuses, hash_entries);

  bk_node *hash_tree = NULL;

  for (usize i = 0; i < file_count; i++) {
    /* Current file */
    ak_file *file = &kv_A(files, i);
    enum AK_STATUS result = file_statuses[i];
    usize segment_start_idx = (i * config->segments);
    /* Check the result saved by the thread */

    /* Failed to hash a file */
    if (result == AK_IO_FAIL) {
      log_debug("Failed to hash `%s`", file->path);
      continue;
    }

    /* We skipped this file for being too short */
    if (result == AK_SKIP_SHORT_DURATION) {
      continue;
    }

    /* Some other error occured */
    if ((result != AK_OK) && (result != AK_STATUS_FILE_CACHED)) {
      log_error("Some other error occured for '%s'", ak_file_name(file));
      continue;
    }

    /* File was loaded from cache */
    if (result == AK_STATUS_FILE_CACHED) {
      log_trace("`%s` was loaded from cache (did not need to hash).", ak_file_name(file));
    }

    /* Add items to bk hash */
    for (usize segment_off = 0; segment_off < config->segments; segment_off++) {
      usize curr_seg_idx = segment_start_idx + segment_off;
      u64 curr_hash = hash_entries[curr_seg_idx].hash;
      bk_tree_insert(&hash_tree, curr_hash, i);
    }
  }

  /* Generate report */
  ak_report report = ak_report_build(&files, file_statuses, hash_entries, config, hash_tree);
  /* Print report */
  ak_report_print(config, &report, &files, file_statuses, hash_entries);

  /* CLEANUP */
  ak_report_destroy(&report);
  bk_tree_node_free(hash_tree);

  /* Close the database */
  if (cache_enabled) {
    cache_shutdown();
  }

  return 0;
}

/**
 * Configure locales to safe values.
 *
 * Enforce predictable formatting/sorting/string behaviour by overriding hosts locale settings.
 * - LC_NUMERIC: Force usage of '.' as decimal seperator.
 * - LC_COLLATE: Force standard ASCII/byte-order string comparisons and collation.
 *
 * @warn We modify global state and therefore this function is not threadsafe.
 * We should always invoke this very EARLY in the program.
 *
 * @return 0 on success, or -1 if any `setlocale()` call fails.
 */
static int setup_locales (void) {
  /* NOLINTBEGIN (concurrency-mt-unsafe) */

  /* Force numbers and math back to the safe "C" standard.
   * Prevents the decimal/comma bug when parsing/printing numbers (floats) */
  if (setlocale(LC_NUMERIC, "C") == NULL) {
    fprintf(stderr, "Failed to set locale LC_NUMERIC\n");
    return -1;
  }

  /* Force sorting/comparisons to C so string comparisons are predictable */
  if (setlocale(LC_COLLATE, "C") == NULL) {
    fprintf(stderr, "Failed to set locale LC_COLLATE\n");
    return -1;
  }

  return 0;
  /* NOLINTEND */
}

AK_DEFINE_AUTO(argv_paths, ak_paths, kv_destroy(*ak__obj))

/**
 * @brief Application entry point.
 *
 * Sets up safe locales, parses CLI arguments, initializes logging,
 * and then hands off execution to the main driver function.
 *
 * @param argc
 * @param argv
 *
 * @return 0 for success, non-zero for failure.
 */
int main (int argc, char *argv[]) {

  if (setup_locales()) {
    return -1;
  }

  ak_signals_ctx signals;
  if (ak_signals_install(&signals) != 0) {
    fputs("Failed to install signal handling", stderr);
    return -1;
  }
  assert(atomic_is_lock_free(signals.on_shutdown));

  /* Retrieve default configuration */
  ak_config config = anukrta_default_config();

  ak_paths paths AK_AUTO(argv_paths) = KV_INITIAL_VALUE; /**< Paths from argv (if any). */
  ak_cli_action action = AK_CLI_RUN;                     /**< What we should do after parsing argv. */

  action = ak_cli_parse(argc, argv, &config, &paths, stderr);

  /* If we're told to exit by CLI parser... */
  if (action != AK_CLI_RUN) {
    return (action == AK_CLI_EXIT_OK) ? EXIT_SUCCESS : EXIT_FAILURE;
  }

  /* Logging Setup */
  pthread_mutex_t log_mutex;
  pthread_mutex_init(&log_mutex, NULL);

  if (config.verbosity > 0) {
    ak_cli_print_config(stderr, &config);
  }
  ak_logging_init(config.verbosity, config.av_log_level, &log_mutex);

  /* Start of program */
  log_debug("%s now running...", argv[0]);

  int driver_ret = anukrta_driver(&config, &paths, &signals);
  pthread_mutex_destroy(&log_mutex);

  if (driver_ret == AK_NO_MEDIA_FOUND) {
    puts(AK_CLI_NAME_STR ": No valid media files were found!");
    return 0;
  }

  return driver_ret;
}

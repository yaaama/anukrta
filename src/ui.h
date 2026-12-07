#ifndef AK_UI_H_
#define AK_UI_H_
#include <pthread.h> /* IWYU pragma: keep */
#include <stdatomic.h>
#include <time.h>

#include "config.h"
#include "defs.h"
#include "term.h"
#include "util.h"

/**
 * High-level progress bar state.
 */
typedef struct ak_ui_ctx {
  struct timespec start_time;
  ak_term_ctx *term;
  const char *label;
  pthread_t monitor_thread;
  atomic_size_t *completed_count;
  usize total_count;
  atomic_bool is_active;
  bool is_interactive;
} ak_ui_ctx;

/** Check for whether we should initialise & display the progress bar. */
static inline bool ak_ui_should_display_progress_bar (ak_config *config) {
  return ak_flag_has(config->runtime_flags, AK_RUNTIME_FLAG_PROGRESS_BAR) && (config->verbosity == 0) &&
         (config->av_log_level == AK_LAV_LOG_AUTO || config->av_log_level == AK_LAV_LOG_QUIET);
}

/**
 * @brief Allocate and initialize the UI context.
 *
 * @param term Pointer to terminal struct context.
 * @param ui UI context to initialise.
 * @return int -1 on failure, 0 on success.
 */
int ak_ui_ctx_init(ak_term_ctx *term, ak_ui_ctx *ui);

/**
 * Destroy UI context, restore terminal state, and free memory.
 */
void ak_ui_destroy(ak_ui_ctx *ctx);

AK_DEFINE_AUTO(ui_ctx, ak_ui_ctx *, if (ak__obj) ak_ui_destroy(*ak__obj))

/**
 * Start the progress bar monitor thread.
 *
 * @param ctx UI context.
 * @param completed_count Pointer to atomic counter incremented by workers.
 * @param total_count Total number of items to process.
 * @param label Task name/description to display next to the bar.
 * @return 0 on success, negative error code on failure.
 */
int ak_ui_progress_start(ak_ui_ctx *ctx,
                         atomic_size_t *completed_count,
                         usize total_count,
                         const char *label);

/**
 * Stop the progress monitor thread and clear the progress bar from terminal.
 *
 * @param ctx UI context.
 */
void ak_ui_progress_stop(ak_ui_ctx *ctx);

#endif  // AK_UI_H_

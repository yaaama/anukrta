#ifndef AK_DEFS_H_
#define AK_DEFS_H_

#include <stddef.h>
#include <stdint.h>

#include "util.h"

#define AK_CLI_NAME anukrta
#define AK_CLI_NAME_STR AK_STRINGIFY(AK_CLI_NAME)

/**
 * @name Type Definitions
 * Shorthand fixed-width integer and primitive type definitions used throughout the codebase.
 * @{
 */
typedef uint8_t u8;   /**< 8-bit unsigned integer */
typedef int32_t i32;  /**< 32-bit signed integer */
typedef int64_t i64;  /**< 64-bit signed integer */
typedef uint32_t u32; /**< 32-bit unsigned integer */
typedef uint64_t u64; /**< 64-bit unsigned integer */
typedef float f32;    /**< 32-bit floating-point number (single precision) */
typedef double f64;   /**< 64-bit floating-point number (double precision) */
typedef uint8_t byte; /**< Raw byte representation (alias for u8/uint8_t) */

/**
 * Unsigned integer capable of holding a pointer.
 *
 * From man page:
 * ```
 * uintptr_t is an unsigned integer type such that any valid (void  *)  value
 * can  be  converted to this type and then converted back.  It is capable of
 * storing values in the range [0, UINTPTR_MAX].
 * ```
 */
typedef uintptr_t uptr;

/**
 * Signed integer capable of holding a pointer securely.
 *
 * From man page:
 * ```
 * intptr_t  is  a signed integer type such that any valid (void *) value can
 * be converted to this type and then converted back.
 * It is capable of storing values in the range [INTPTR_MIN, INTPTR_MAX].
 * ```
 */
typedef intptr_t sptr;
typedef ptrdiff_t pdiff;  /**< Unsigned integer capable of holding a pointer securely */
typedef size_t usize;     /**< Unsigned integer for object sizes, memory sizing, and array indexing */
typedef uint32_t flags32; /**< 32-bit unsigned integer explicitly used for bitwise flags/masks */

/** @} */  // END Type Definitions

/* Maximum number of video segments to process */
#define AK_MAX_VIDEO_SEGMENTS 20
/* Maximum number of bits that can differ between two 64 bit integers. */
#define AK_HAMMING_MAX 64
/* Number of bits common between two 64 bit integers cannot be lower than 0. */
#define AK_HAMMING_MIN 0

typedef struct ak_hash_entry {
  u64 hash;
  i64 timestamp;
} ak_hash_entry;

typedef enum AK_STATUS : int32_t {
  AK_OK = 0,              /**< Function executed successfully. */
  AK_IO_FAIL,             /**< IO failure. */
  AK_NO_MEM,              /**< Out of memory/ could not allocate memory. */
  AK_NO_MEDIA_FOUND,      /**< No media files were found. */
  AK_NO_VIDEO_STREAM,     /**< No video stream. */
  AK_STATUS_FILE_PENDING, /**< File is pending processing. */
  AK_STATUS_FILE_CACHED,  /**< File is already in the database. */
  AK_SKIP_SHORT_DURATION, /**< Video file is too short to process. */
  AK_SKIP_FRAME_BLACK,    /**< Frame is too dark to process. */
  AK_LIBAV_FAIL,          /**< Some error occured whilst using libav */
} AK_STATUS;

/**
 * @def CACHE_LINE_SIZE
 * @brief Number of bytes in a single cache line.
 */
#ifndef CACHE_LINE_SIZE
/* Apple Silicon (M1/M2/M3) uses 128-byte cache lines */
#  if defined(__APPLE__) && defined(__aarch64__)
#    define CACHE_LINE_SIZE 128
/* IBM PowerPC and mainframes also often use 128 */
#  elif defined(__powerpc__) || defined(__s390x__)
#    define CACHE_LINE_SIZE 128
/* x86, x86_64, and standard ARM all use 64 */
#  else
#    define CACHE_LINE_SIZE 64
#  endif
#endif
/** Number of integer types that fit within a single cache line. */
#define CACHE_STRIDE_INT (CACHE_LINE_SIZE / sizeof(int))
/** Number of `long` types that fit within a single cache line. */
#define CACHE_STRIDE_LONG (CACHE_LINE_SIZE / sizeof(long))
/** Number of `long long` types that fit within a single cache line. */
#define CACHE_STRIDE_LLONG (CACHE_LINE_SIZE / sizeof(long long))
/** Number of `char` types that will fit within a single cache line. */
#define CACHE_STRIDE_CHAR (CACHE_LINE_SIZE / sizeof(char))
/** Number of `float` types that will fit within a single cache line. */
#define CACHE_STRIDE_FLOAT (CACHE_LINE_SIZE / sizeof(float))
/** Number of `double` types that will fit within a single cache line. */
#define CACHE_STRIDE_DOUBLE (CACHE_LINE_SIZE / sizeof(double))

#endif  // AK_DEFS_H_

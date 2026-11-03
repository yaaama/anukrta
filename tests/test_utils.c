#include <criterion/criterion.h>
#include <criterion/new/assert.h>
#include <criterion/redirect.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>

#include "defs.h"
#include "util.h"

static void setup (void) {
  cr_redirect_stdout();
  cr_redirect_stderr();
}

TestSuite(util, .init = setup, .description = "Utility-related unit tests");

Test (util, math_maximum) {
  cr_assert(eq(int, MAXIMUM(10, 20), 20));
  cr_assert(eq(int, MAXIMUM(-5, -10), -5));
  cr_assert(epsilon_eq(dbl, MAXIMUM(15.5, 15.4), 15.5, 0.001));
  cr_assert(eq(int, MAXIMUM_3(10, 30, 20), 30));
  cr_assert(eq(int, MAXIMUM_3(40, 30, 20), 40));
  cr_assert(eq(int, MAXIMUM_3(10, 20, 50), 50));
}

Test (util, math_minimum) {
  cr_assert(eq(int, MINIMUM(10, 20), 10));
  cr_assert(eq(int, MINIMUM(-5, -10), -10));
  cr_assert(eq(int, MINIMUM_3(10, 30, 20), 10));
  cr_assert(eq(int, MINIMUM_3(40, 30, 20), 20));
  cr_assert(eq(int, MINIMUM_3(10, 20, 5), 5));
}

Test (util, math_clamp) {
  cr_assert(eq(int, CLAMP_BETWEEN(50, 0, 100), 50));
  cr_assert(eq(int, CLAMP_BETWEEN(-10, 0, 100), 0));
  cr_assert(eq(int, CLAMP_BETWEEN(150, 0, 100), 100));
  cr_assert(eq(int, CLAMP_BETWEEN(0, 0, 100), 0));
  cr_assert(eq(int, CLAMP_BETWEEN(100, 0, 100), 100));
}

Test (util, math_absolute_difference_and_range) {
  cr_assert(eq(int, ABSOLUTE(10), 10));
  cr_assert(eq(int, ABSOLUTE(-10), 10));
  cr_assert(eq(u32, DIFF(10U, 25U), 15));
  cr_assert(eq(u32, DIFF(25U, 10U), 15));
  cr_assert(eq(int, IN_RANGE(5, 1, 5), 1));
  cr_assert(zero(int, IN_RANGE(0, 1, 5)));
}

Test (util, bits_roundup_32) {
  u32 a = 5;
  ROUNDUP_32(a);
  cr_assert(eq(u32, a, 8), "5 should round up to 8, but got %u", a);

  u32 b = 16;
  ROUNDUP_32(b);
  cr_assert(eq(u32, b, 16));

  u32 c = 0;
  ROUNDUP_32(c);
  cr_assert(eq(u32, c, 0));

  u32 d = 1;
  ROUNDUP_32(d);
  cr_assert(eq(u32, d, 1));
}

Test (util, bits_roundup_64) {
  u64 a = 0x100000001ULL;
  ROUNDUP_64(a);
  cr_assert(eq(u64, a, 0x200000000ULL));

  u64 b = 3;
  ROUNDUP_64(b);
  cr_assert(eq(u64, b, 4));
}

Test (util, array_size) {
  int arr_int[15];
  double arr_dbl[42];
  cr_assert(eq(sz, AK_ARRAY_SIZE(arr_int), 15));
  cr_assert(eq(sz, AK_ARRAY_SIZE(arr_dbl), 42));
}

Test (util, time_conversions) {
  cr_assert(eq(i64, ak_time_sec_microsec(1.5), 1500000));
  cr_assert(eq(i64, ak_time_sec_microsec(0.0), 0));
  cr_assert(eq(i64, ak_time_sec_microsec(-1.5), 0));
  cr_assert(eq(i64, ak_time_sec_microsec(0.0000006), 1));
  cr_assert(epsilon_eq(dbl, ak_time_microsec_sec(2000000), 2.0, 0.00001));
  cr_assert(epsilon_eq(dbl, ak_time_microsec_sec(-500000), -0.5, 0.00001));
}

Test (util, hamming) {
  uint64_t v1 = 0b1010;
  uint64_t v2 = 0b1111;
  cr_assert(eq(int, hamming_distance(v1, v2), 2));
  cr_assert(eq(int, hamming_distance(v2, v1), 2));
  cr_assert(eq(int, hamming_distance(v1, v1), 0));
  cr_assert(eq(int, hamming_distance(0xFFFFFFFFFFFFFFFFULL, 0), 64));
}

Test (util, constants) {
  cr_assert(eq(u64, KILOBYTE(1), 1000));
  cr_assert(eq(u64, KIBIBYTE(1), 1024));
  cr_assert(eq(u64, MEGABYTE(1), 1000000ULL));
  cr_assert(eq(u64, MEBIBYTE(1), 1024ULL * 1024ULL));
  cr_assert(eq(u64, GIGABYTE(1), 1000000000ULL));
  cr_assert(eq(u64, GIBIBYTE(1), 1024ULL * 1024ULL * 1024ULL));
}

Test (util, pp_stringify) {
  cr_assert(eq(str, AK_STRINGIFY(123), "123"));
#define AK_TEST_STRINGIFY_VALUE 456
  cr_assert(eq(str, AK_STRINGIFY(AK_TEST_STRINGIFY_VALUE), "456"));
#undef AK_TEST_STRINGIFY_VALUE
}

Test (util, pp_glue) {
  int test_val = 50;
  cr_assert(eq(int, AK_JOIN(test, _val), 50));
}

Test (util, death_panic, .signal = SIGABRT) {
  AK_PANIC("This is an expected panic");
}

Test (util, death_die, .signal = SIGABRT) {
  AK_DIE("This is an expected fatal exit");
}

Test (util, death_todo, .signal = SIGABRT) {
  AK_TODO("This feature isn't ready");
}

#ifdef AK_DEBUG
Test (util, death_assume_fail, .signal = SIGABRT) {
  AK_ASSUME(1 == 2);
}

Test (util, death_assume_success) {
  AK_ASSUME(1 == 1);
}
#endif

Test (util, death_check_fail, .signal = SIGABRT) {
  AK_CHECK(1 == 2);
}

Test (util, death_check_success) {
  AK_CHECK(1 == 1);
}

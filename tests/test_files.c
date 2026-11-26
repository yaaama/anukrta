#include <criterion/criterion.h>
#include <stdlib.h>

#include "explore.h"
#include "fourcc.h"

TestSuite(FileUtilities, .description = "Tests for path and file-extension utilities");

static void assert_stem (const char *path, const char *expected) {
  char *stem = ak_path_basename_stem(path);
  cr_assert_not_null(stem);
  cr_assert_str_eq(stem, expected);
  free(stem);
}

Test (FileUtilities, basename) {
  cr_assert_str_eq(ak_path_basename("/etc/random/filename.mp4"), "filename.mp4");
  cr_assert_str_eq(ak_path_basename("filename.mp4"), "filename.mp4");
  cr_assert_str_eq(ak_path_basename("/etc/directory/"), "");
}

Test (FileUtilities, basename_stem) {
  assert_stem("/etc/random/filename.mp4", "filename");
  assert_stem("/etc/random/noextension", "noextension");
  assert_stem("filename.mp4", "filename");
  assert_stem("archive.backup.mp4", "archive.backup");
  assert_stem("/etc/directory/directory2/", "");
}

Test (FileUtilities, hidden_file_stems) {
  assert_stem(".profile", ".profile");
  assert_stem(".hidden.mp4", ".hidden");
  assert_stem("/tmp/.video.mkv", ".video");
}

Test (FileUtilities, every_advertised_extension_is_accepted) {
#define X(id, c1, c2, c3, c4, lower, upper)                    \
  do {                                                         \
    cr_assert(ak_explore_ext_supported("clip." lower));        \
    cr_assert(ak_explore_ext_supported("clip." upper));        \
    cr_assert(ak_explore_ext_supported("clip.backup." lower)); \
  } while (0);
  AK_VIDEO_EXT_TABLE
#undef X
}

Test (FileUtilities, supported_extensions) {
  cr_assert(ak_explore_ext_supported(".mp4"));
  cr_assert(ak_explore_ext_supported("webvideo.webm"));
  cr_assert(ak_explore_ext_supported("webvideo.WEBM"));
  cr_assert(ak_explore_ext_supported("webvideo.mpeg"));
  cr_assert(ak_explore_ext_supported("/dir/.mp4"));
  cr_assert(ak_explore_ext_supported("/dir/.hidden.MP4"));
  cr_assert(ak_explore_ext_supported("/dir/.hidden.mP4"));
}

Test (FileUtilities, unsupported_extensions_are_rejected) {
  cr_assert(!ak_explore_ext_supported("README"));
  cr_assert(!ak_explore_ext_supported("README.md"));
  cr_assert(!ak_explore_ext_supported("video."));
  cr_assert(!ak_explore_ext_supported("video.x"));
  cr_assert(!ak_explore_ext_supported("video.toolong"));
  cr_assert(!ak_explore_ext_supported("video.mp4.backup"));
}

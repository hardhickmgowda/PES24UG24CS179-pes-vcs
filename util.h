// util.h — Shared filesystem/mode helpers used across PES-VCS modules.
//
// These utilities consolidate patterns that were previously duplicated in
// object.c, index.c, tree.c and commit.c:
//   - reading an entire file into a heap buffer
//   - writing a file atomically (temp file + fsync + rename)
//   - deriving a Git-style file mode from stat() metadata

#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

// ─── File mode constants ─────────────────────────────────────────────────────

#define MODE_FILE 0100644  // regular file
#define MODE_EXEC 0100755  // executable file
#define MODE_DIR  0040000  // directory

// Derive the Git-style mode (MODE_DIR / MODE_EXEC / MODE_FILE) from stat info.
uint32_t mode_from_stat(const struct stat *st);

// ─── File I/O helpers ────────────────────────────────────────────────────────

// Read the entire contents of `path` into a freshly malloc'd buffer.
// On success, *data_out points to the buffer (caller must free) and *len_out
// holds its length in bytes. A zero-length file yields a valid 1-byte buffer
// with *len_out == 0. Returns 0 on success, -1 on error.
int read_file(const char *path, void **data_out, size_t *len_out);

// Write `len` bytes of `data` to `path` atomically: the bytes are first written
// to a temp file in the same directory, fsync'd, then rename()'d into place, and
// finally the containing directory is fsync'd. The destination directory must
// already exist. Returns 0 on success, -1 on error.
int atomic_write_file(const char *path, const void *data, size_t len);

#endif // UTIL_H

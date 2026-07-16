// util.c — Shared filesystem/mode helpers. See util.h for documentation.

#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

uint32_t mode_from_stat(const struct stat *st) {
    if (S_ISDIR(st->st_mode))  return MODE_DIR;
    if (st->st_mode & S_IXUSR) return MODE_EXEC;
    return MODE_FILE;
}

int read_file(const char *path, void **data_out, size_t *len_out) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    long file_size = ftell(f);
    if (file_size < 0) { fclose(f); return -1; }
    rewind(f);

    // malloc(0) may return NULL; always allocate at least one byte.
    size_t len = (size_t)file_size;
    void *buf = malloc(len > 0 ? len : 1);
    if (!buf) { fclose(f); return -1; }

    if (len > 0 && fread(buf, 1, len, f) != len) {
        fclose(f);
        free(buf);
        return -1;
    }
    fclose(f);

    *data_out = buf;
    *len_out = len;
    return 0;
}

int atomic_write_file(const char *path, const void *data, size_t len) {
    // Build a temp-file template in the same directory as `path` so that the
    // final rename() is atomic (same filesystem).
    char tmp_path[600];
    const char *slash = strrchr(path, '/');
    char dir[512];
    if (slash) {
        size_t dir_len = (size_t)(slash - path);
        if (dir_len >= sizeof(dir)) return -1;
        memcpy(dir, path, dir_len);
        dir[dir_len] = '\0';
        snprintf(tmp_path, sizeof(tmp_path), "%s/.tmp_XXXXXX", dir);
    } else {
        dir[0] = '.';
        dir[1] = '\0';
        snprintf(tmp_path, sizeof(tmp_path), ".tmp_XXXXXX");
    }

    int fd = mkstemp(tmp_path);
    if (fd < 0) return -1;

    // Preserve conventional readable permissions (mkstemp creates 0600).
    fchmod(fd, 0644);

    // Write all bytes, handling short writes.
    const uint8_t *p = (const uint8_t *)data;
    size_t remaining = len;
    while (remaining > 0) {
        ssize_t n = write(fd, p, remaining);
        if (n < 0) {
            close(fd);
            unlink(tmp_path);
            return -1;
        }
        p += n;
        remaining -= (size_t)n;
    }

    if (fsync(fd) < 0) {
        close(fd);
        unlink(tmp_path);
        return -1;
    }
    close(fd);

    if (rename(tmp_path, path) < 0) {
        unlink(tmp_path);
        return -1;
    }

    // Sync the containing directory so the rename is durable.
    int dir_fd = open(dir, O_RDONLY);
    if (dir_fd >= 0) {
        fsync(dir_fd);
        close(dir_fd);
    }

    return 0;
}

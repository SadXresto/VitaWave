// VitaWave - filesystem helpers (Vita ux0:/app0: aware, host-test friendly)
#ifndef VW_FS_H
#define VW_FS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VW_PATH_MAX 512
#define VW_NAME_MAX 256

typedef struct {
    char    path[VW_PATH_MAX];
    char    name[VW_NAME_MAX];
    bool    is_dir;
    int64_t size;
} FsEntry;

void fs_path_join(char *out, size_t n, const char *a, const char *b);
bool fs_exists(const char *path);
bool fs_is_dir(const char *path);
int64_t fs_size(const char *path);
bool fs_mkdir_p(const char *path);
bool fs_remove(const char *path);
bool fs_rename(const char *from, const char *to);

// Reads a whole file into a malloc'ed buffer (NUL terminated). Caller frees.
char *fs_read_file(const char *path, size_t *out_len);
// Writes through a temporary file then renames, so a crash cannot leave a
// truncated settings/playlist file behind.
bool fs_write_file_atomic(const char *path, const void *data, size_t len);
bool fs_write_text_atomic(const char *path, const char *text);
bool fs_append_text(const char *path, const char *text);

// Lists one directory (no recursion). Returns the number written to `out`.
int fs_list_dir(const char *path, FsEntry *out, int max_entries);

typedef void (*FsWalkFn)(void *ctx, const FsEntry *entry);
// Recursively walks `dir`. Skips hidden entries, caps depth and ignores entries
// it cannot stat. The callback receives paths valid only for its lifetime.
void fs_walk(const char *dir, int max_depth, FsWalkFn fn, void *ctx);

// Same, but `descend` is asked about every directory first; returning false
// prunes the whole subtree. Used to skip system folders during a device scan.
typedef bool (*FsDescendFn)(void *ctx, const char *path, const char *name);
void fs_walk_ex(const char *dir, int max_depth, FsDescendFn descend, FsWalkFn fn, void *ctx);

bool fs_is_music_file(const char *path);

#endif

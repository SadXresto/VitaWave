// Host-test replacements for the Vita-only modules the tested code links
// against: logging and the filesystem layer. Everything here is plain POSIX so
// the parsers and data structures can be exercised on a PC.
#include "core/fs.h"
#include "platform/platform.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// --- logging --------------------------------------------------------------
static const char *g_error = "";

void log_init(const char *path) { (void)path; }
void log_shutdown(void) {}

void log_write(const char *level, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (getenv("VW_TEST_VERBOSE")) {
        fprintf(stderr, "[%s] ", level);
        vfprintf(stderr, fmt, ap);
        fputc('\n', stderr);
    }
    va_end(ap);
}

void log_set_error(const char *fmt, ...) { (void)fmt; g_error = "error"; }
const char *log_last_error(void) { return g_error; }
void log_clear_error(void) { g_error = ""; }

// --- platform -------------------------------------------------------------
const char *platform_data_dir(void) {
    const char *dir = getenv("VW_TEST_DIR");
    if (!dir || !*dir) dir = "/tmp/vw_hosttests";
    fs_mkdir_p(dir);
    return dir;
}

// --- filesystem -----------------------------------------------------------
void fs_path_join(char *out, size_t n, const char *a, const char *b) {
    if (!b || !*b) {
        snprintf(out, n, "%s", a ? a : "");
        return;
    }
    if (b[0] == '/') {
        snprintf(out, n, "%s", b);
        return;
    }
    size_t len = a ? strlen(a) : 0;
    if (len > 0 && a[len - 1] == '/') snprintf(out, n, "%s%s", a, b);
    else snprintf(out, n, "%s/%s", a ? a : ".", b);
}

bool fs_exists(const char *path) { return access(path, F_OK) == 0; }

bool fs_is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int64_t fs_size(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (int64_t)st.st_size;
}

bool fs_mkdir_p(const char *path) {
    char tmp[VW_PATH_MAX];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    return mkdir(tmp, 0755) == 0 || fs_is_dir(tmp);
}

bool fs_remove(const char *path) { return remove(path) == 0; }

bool fs_rename(const char *from, const char *to) { return rename(from, to) == 0; }

char *fs_read_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    if (len < 0) len = 0;
    fseek(f, 0, SEEK_SET);
    char *data = (char *)malloc((size_t)len + 1);
    if (!data) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(data, 1, (size_t)len, f);
    fclose(f);
    data[got] = '\0';
    if (out_len) *out_len = got;
    return data;
}

bool fs_write_file_atomic(const char *path, const void *data, size_t len) {
    char tmp[VW_PATH_MAX];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        remove(tmp);
        return false;
    }
    return rename(tmp, path) == 0;
}

bool fs_write_text_atomic(const char *path, const char *text) {
    return fs_write_file_atomic(path, text, strlen(text));
}

bool fs_append_text(const char *path, const char *text) {
    FILE *f = fopen(path, "ab");
    if (!f) return false;
    bool ok = fwrite(text, 1, strlen(text), f) == strlen(text);
    fclose(f);
    return ok;
}

int fs_list_dir(const char *path, FsEntry *out, int max_entries) {
    (void)path;
    (void)out;
    (void)max_entries;
    return 0;
}

void fs_walk_ex(const char *dir, int max_depth, FsDescendFn descend, FsWalkFn fn, void *ctx) {
    if (!dir || max_depth < 0) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        FsEntry e;
        memset(&e, 0, sizeof e);
        fs_path_join(e.path, sizeof e.path, dir, de->d_name);
        snprintf(e.name, sizeof e.name, "%s", de->d_name);
        e.is_dir = fs_is_dir(e.path);
        if (e.is_dir) {
            if (!descend || descend(ctx, e.path, e.name))
                fs_walk_ex(e.path, max_depth - 1, descend, fn, ctx);
        } else {
            e.size = fs_size(e.path);
            if (fn) fn(ctx, &e);
        }
    }
    closedir(d);
}

void fs_walk(const char *dir, int max_depth, FsWalkFn fn, void *ctx) {
    fs_walk_ex(dir, max_depth, NULL, fn, ctx);
}

bool fs_is_music_file(const char *path) {
    const char *ext = strrchr(path, '.');
    if (!ext) return false;
    return !strcasecmp(ext, ".mp3") || !strcasecmp(ext, ".flac") || !strcasecmp(ext, ".wav") ||
           !strcasecmp(ext, ".ogg");
}

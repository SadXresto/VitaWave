#include "core/fs.h"

#include "core/log.h"
#include "core/util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(VITA)
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#endif

void fs_path_join(char *out, size_t n, const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    size_t la = strlen(a);
    if (la && (a[la - 1] == '/' || a[la - 1] == '\\')) {
        snprintf(out, n, "%s%s", a, b);
    } else {
        snprintf(out, n, "%s/%s", a, b);
    }
}

#if defined(VITA)

bool fs_exists(const char *path) {
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0;
}

bool fs_is_dir(const char *path) {
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return false;
    return SCE_S_ISDIR(st.st_mode);
}

int64_t fs_size(const char *path) {
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return -1;
    return (int64_t)st.st_size;
}

bool fs_mkdir_p(const char *path) {
    char tmp[VW_PATH_MAX];
    util_copy(tmp, sizeof tmp, path);
    size_t len = strlen(tmp);
    if (!len) return false;
    // Strip a trailing slash so the final component is created too.
    while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\')) tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            char save = *p;
            *p = '\0';
            if (!fs_exists(tmp)) {
                int rc = sceIoMkdir(tmp, 0777);
                if (rc < 0) LOGE("mkdir_p: %s failed 0x%08X", tmp, (unsigned)rc);
            }
            *p = save;
        }
    }
    if (!fs_exists(tmp)) {
        int rc = sceIoMkdir(tmp, 0777);
        if (rc < 0) LOGE("mkdir_p: %s failed 0x%08X", tmp, (unsigned)rc);
    }
    bool ok = fs_is_dir(path);
    if (!ok) LOGE("mkdir_p: %s is still missing", path);
    return ok;
}

bool fs_remove(const char *path) { return sceIoRemove(path) >= 0; }

bool fs_rename(const char *from, const char *to) { return sceIoRename(from, to) >= 0; }

int fs_list_dir(const char *path, FsEntry *out, int max_entries) {
    SceUID dfd = sceIoDopen(path);
    if (dfd < 0) return 0;
    int count = 0;
    SceIoDirent ent;
    memset(&ent, 0, sizeof ent);
    while (count < max_entries && sceIoDread(dfd, &ent) > 0) {
        if (!ent.d_name[0]) continue;
        if (strcmp(ent.d_name, ".") == 0 || strcmp(ent.d_name, "..") == 0) continue;
        FsEntry *e = &out[count];
        fs_path_join(e->path, sizeof e->path, path, ent.d_name);
        util_copy(e->name, sizeof e->name, ent.d_name);
        e->is_dir = SCE_S_ISDIR(ent.d_stat.st_mode) != 0;
        e->size = (int64_t)ent.d_stat.st_size;
        count++;
        memset(&ent, 0, sizeof ent);
    }
    sceIoDclose(dfd);
    return count;
}

#else  // host build (unit tests)

#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

bool fs_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

bool fs_is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int64_t fs_size(const char *path) {
    struct stat st;
    if (stat(path, &st) < 0) return -1;
    return (int64_t)st.st_size;
}

bool fs_mkdir_p(const char *path) {
    char tmp[VW_PATH_MAX];
    util_copy(tmp, sizeof tmp, path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return false;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return false;
    return fs_is_dir(path);
}

bool fs_remove(const char *path) { return remove(path) == 0; }
bool fs_rename(const char *from, const char *to) { return rename(from, to) == 0; }

int fs_list_dir(const char *path, FsEntry *out, int max_entries) {
    DIR *d = opendir(path);
    if (!d) return 0;
    int count = 0;
    struct dirent *de;
    while (count < max_entries && (de = readdir(d))) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        FsEntry *e = &out[count];
        fs_path_join(e->path, sizeof e->path, path, de->d_name);
        util_copy(e->name, sizeof e->name, de->d_name);
        e->is_dir = fs_is_dir(e->path);
        e->size = e->is_dir ? 0 : fs_size(e->path);
        count++;
    }
    closedir(d);
    return count;
}

#endif

char *fs_read_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long len = ftell(f);
    if (len < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    char *buf = (char *)malloc((size_t)len + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)len, f);
    fclose(f);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

bool fs_write_file_atomic(const char *path, const void *data, size_t len) {
    char tmp[VW_PATH_MAX + 8];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        LOGE("open for write failed: %s", tmp);
        return false;
    }
    size_t wrote = fwrite(data, 1, len, f);
    fflush(f);
    fclose(f);
    if (wrote != len) {
        LOGE("short write: %s (%u/%u)", tmp, (unsigned)wrote, (unsigned)len);
        fs_remove(tmp);
        return false;
    }
    fs_remove(path);
    if (!fs_rename(tmp, path)) {
        LOGE("rename failed: %s -> %s", tmp, path);
        fs_remove(tmp);
        return false;
    }
    return true;
}

bool fs_write_text_atomic(const char *path, const char *text) {
    return fs_write_file_atomic(path, text, text ? strlen(text) : 0);
}

bool fs_append_text(const char *path, const char *text) {
    FILE *f = fopen(path, "ab");
    if (!f) return false;
    size_t len = strlen(text);
    size_t wrote = fwrite(text, 1, len, f);
    fclose(f);
    return wrote == len;
}

bool fs_is_music_file(const char *path) { return util_path_is_music(path); }

void fs_walk(const char *dir, int max_depth, FsWalkFn fn, void *ctx) {
    fs_walk_ex(dir, max_depth, NULL, fn, ctx);
}

void fs_walk_ex(const char *dir, int max_depth, FsDescendFn descend, FsWalkFn fn, void *ctx) {
    if (!dir || max_depth < 0) return;
#if defined(VITA)
    SceUID dfd = sceIoDopen(dir);
    if (dfd < 0) return;
    SceIoDirent ent;
    memset(&ent, 0, sizeof ent);
    while (sceIoDread(dfd, &ent) > 0) {
        if (!ent.d_name[0] || ent.d_name[0] == '.') {
            memset(&ent, 0, sizeof ent);
            continue;
        }
        FsEntry e;
        memset(&e, 0, sizeof e);
        fs_path_join(e.path, sizeof e.path, dir, ent.d_name);
        util_copy(e.name, sizeof e.name, ent.d_name);
        e.is_dir = SCE_S_ISDIR(ent.d_stat.st_mode) != 0;
        e.size = (int64_t)ent.d_stat.st_size;
        memset(&ent, 0, sizeof ent);
        if (e.is_dir) {
            if (!descend || descend(ctx, e.path, e.name))
                fs_walk_ex(e.path, max_depth - 1, descend, fn, ctx);
        } else if (fn) {
            fn(ctx, &e);
        }
    }
    sceIoDclose(dfd);
#else
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        FsEntry e;
        memset(&e, 0, sizeof e);
        fs_path_join(e.path, sizeof e.path, dir, de->d_name);
        util_copy(e.name, sizeof e.name, de->d_name);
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
#endif
}

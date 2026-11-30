#include "library/library.h"

#include "core/fs.h"
#include "core/log.h"
#include "platform/platform.h"
#include "core/str.h"
#include "core/util.h"
#include "library/tags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct VwLibrary {
    char      root[VW_PATH_MAX];
    VwTrack  *tracks;
    int       count;
    int       cap;
    VwAlbum  *albums;
    int       album_count;
    VwArtist *artists;
    int       artist_count;
    int       max_dirs;
    int       max_tracks;
};

// A full memory card can hold far more folders than songs; stop walking after
// this many so the scan always finishes. A 32 GB card of music is well under.
#define VW_SCAN_MAX_DIRS   20000
#define VW_SCAN_MAX_TRACKS 30000

uint32_t vw_path_hash(const char *path) {
    uint32_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)path; p && *p; ++p) {
        h ^= *p;
        h *= 16777619u;
    }
    return h;
}

VwLibrary *library_create(const char *root) {
    VwLibrary *lib = (VwLibrary *)calloc(1, sizeof(VwLibrary));
    if (!lib) return NULL;
    util_copy(lib->root, sizeof lib->root, root ? root : "ux0:/music");
    lib->max_dirs = VW_SCAN_MAX_DIRS;
    lib->max_tracks = VW_SCAN_MAX_TRACKS;
    return lib;
}

void library_destroy(VwLibrary *lib) {
    if (!lib) return;
    free(lib->tracks);
    free(lib->albums);
    free(lib->artists);
    free(lib);
}

const char *library_root(const VwLibrary *lib) { return lib ? lib->root : ""; }
int library_count(const VwLibrary *lib) { return lib ? lib->count : 0; }

const VwTrack *library_track(const VwLibrary *lib, int index) {
    if (!lib || index < 0 || index >= lib->count) return NULL;
    return &lib->tracks[index];
}

int library_index_of_path(const VwLibrary *lib, const char *path) {
    if (!lib || !path) return -1;
    for (int i = 0; i < lib->count; ++i)
        if (strcmp(lib->tracks[i].path, path) == 0) return i;
    return -1;
}

const VwTrack *library_find_path(const VwLibrary *lib, const char *path) {
    int i = library_index_of_path(lib, path);
    return i >= 0 ? &lib->tracks[i] : NULL;
}

bool library_is_empty(const VwLibrary *lib) { return !lib || lib->count == 0; }

int64_t library_total_duration_ms(const VwLibrary *lib) {
    if (!lib) return 0;
    int64_t total = 0;
    for (int i = 0; i < lib->count; ++i)
        if (lib->tracks[i].duration_ms > 0) total += lib->tracks[i].duration_ms;
    return total;
}

// ---------------------------------------------------------------------------
// Sorting and indexes
// ---------------------------------------------------------------------------
static int cmp_track(const void *a, const void *b) {
    const VwTrack *x = (const VwTrack *)a;
    const VwTrack *y = (const VwTrack *)b;
    int c = str_casecmp(x->artist, y->artist);
    if (c) return c;
    c = str_casecmp(x->album, y->album);
    if (c) return c;
    if (x->track_no != y->track_no) return x->track_no < y->track_no ? -1 : 1;
    c = str_casecmp(x->title, y->title);
    if (c) return c;
    return strcmp(x->path, y->path);
}

static void build_indexes(VwLibrary *lib) {
    free(lib->albums);
    free(lib->artists);
    lib->albums = NULL;
    lib->artists = NULL;
    lib->album_count = 0;
    lib->artist_count = 0;
    if (lib->count == 0) return;

    lib->albums = (VwAlbum *)calloc((size_t)lib->count, sizeof(VwAlbum));
    lib->artists = (VwArtist *)calloc((size_t)lib->count, sizeof(VwArtist));
    if (!lib->albums || !lib->artists) return;

    for (int i = 0; i < lib->count;) {
        const char *album = lib->tracks[i].album[0] ? lib->tracks[i].album : "Unknown Album";
        const char *artist = lib->tracks[i].artist[0] ? lib->tracks[i].artist : "Unknown Artist";
        int j = i + 1;
        while (j < lib->count) {
            const char *a2 = lib->tracks[j].album[0] ? lib->tracks[j].album : "Unknown Album";
            const char *ar2 = lib->tracks[j].artist[0] ? lib->tracks[j].artist : "Unknown Artist";
            if (str_casecmp(a2, album) != 0 || str_casecmp(ar2, artist) != 0) break;
            j++;
        }
        VwAlbum *al = &lib->albums[lib->album_count++];
        util_copy(al->name, sizeof al->name, album);
        util_copy(al->artist, sizeof al->artist, artist);
        al->first = i;
        al->count = j - i;
        al->year = lib->tracks[i].year;
        i = j;
    }

    for (int i = 0; i < lib->count;) {
        const char *artist = lib->tracks[i].artist[0] ? lib->tracks[i].artist : "Unknown Artist";
        int j = i + 1;
        while (j < lib->count) {
            const char *a2 = lib->tracks[j].artist[0] ? lib->tracks[j].artist : "Unknown Artist";
            if (str_casecmp(a2, artist) != 0) break;
            j++;
        }
        VwArtist *ar = &lib->artists[lib->artist_count++];
        util_copy(ar->name, sizeof ar->name, artist);
        ar->first = i;
        ar->count = j - i;
        i = j;
    }
}

static void sort_and_index(VwLibrary *lib) {
    if (lib->count > 1) qsort(lib->tracks, (size_t)lib->count, sizeof(VwTrack), cmp_track);
    build_indexes(lib);
}

int library_album_count(const VwLibrary *lib) { return lib ? lib->album_count : 0; }

const VwAlbum *library_album_at(const VwLibrary *lib, int index) {
    if (!lib || index < 0 || index >= lib->album_count) return NULL;
    return &lib->albums[index];
}

int library_artist_count(const VwLibrary *lib) { return lib ? lib->artist_count : 0; }

const VwArtist *library_artist_at(const VwLibrary *lib, int index) {
    if (!lib || index < 0 || index >= lib->artist_count) return NULL;
    return &lib->artists[index];
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------
int *library_query_all(const VwLibrary *lib, int *count) {
    if (!lib || lib->count == 0) {
        *count = 0;
        return NULL;
    }
    int *out = (int *)malloc(sizeof(int) * (size_t)lib->count);
    if (!out) {
        *count = 0;
        return NULL;
    }
    for (int i = 0; i < lib->count; ++i) out[i] = i;
    *count = lib->count;
    return out;
}

int *library_query_range(const VwLibrary *lib, int first, int count) {
    if (!lib || count <= 0 || first < 0) return NULL;
    if (first + count > lib->count) count = lib->count - first;
    if (count <= 0) return NULL;
    int *out = (int *)malloc(sizeof(int) * (size_t)count);
    if (!out) return NULL;
    for (int i = 0; i < count; ++i) out[i] = first + i;
    return out;
}

int *library_search(const VwLibrary *lib, const char *query, int *count) {
    *count = 0;
    if (!lib || !query || !*query) return NULL;
    int *out = (int *)malloc(sizeof(int) * (size_t)(lib->count > 0 ? lib->count : 1));
    if (!out) return NULL;
    int n = 0;
    for (int i = 0; i < lib->count; ++i) {
        const VwTrack *t = &lib->tracks[i];
        if (str_icontains(t->title, query) || str_icontains(t->artist, query) ||
            str_icontains(t->album, query) || str_icontains(t->genre, query))
            out[n++] = i;
    }
    if (n == 0) {
        free(out);
        return NULL;
    }
    *count = n;
    return out;
}

// "Downloaded or pre-installed" is a path question: files that arrived through
// a browser download, the app's drop folder, or came inside the package.
static bool is_download_path(const char *path) {
    if (!path) return false;
    if (util_starts_with(path, "app0:")) return true;
    if (str_icontains(path, "download")) return true;
    if (str_icontains(path, "/received")) return true;
    return false;
}

int library_download_count(const VwLibrary *lib) {
    if (!lib) return 0;
    int n = 0;
    for (int i = 0; i < lib->count; ++i)
        if (is_download_path(lib->tracks[i].path)) n++;
    return n;
}

int *library_query_downloads(const VwLibrary *lib, int *count) {
    *count = 0;
    if (!lib || lib->count == 0) return NULL;
    int *out = (int *)malloc(sizeof(int) * (size_t)lib->count);
    if (!out) return NULL;
    int n = 0;
    for (int i = 0; i < lib->count; ++i)
        if (is_download_path(lib->tracks[i].path)) out[n++] = i;
    if (n == 0) {
        free(out);
        return NULL;
    }
    *count = n;
    return out;
}

int *library_query_favorites(const VwLibrary *lib, int *count) {
    *count = 0;
    if (!lib) return NULL;
    int *out = (int *)malloc(sizeof(int) * (size_t)(lib->count > 0 ? lib->count : 1));
    if (!out) return NULL;
    int n = 0;
    for (int i = 0; i < lib->count; ++i)
        if (lib->tracks[i].favorite) out[n++] = i;
    if (!n) {
        free(out);
        return NULL;
    }
    *count = n;
    return out;
}

void library_set_favorite(VwLibrary *lib, int index, bool favorite) {
    if (!lib || index < 0 || index >= lib->count) return;
    lib->tracks[index].favorite = favorite;
}

void library_apply_favorites(VwLibrary *lib, bool (*is_favorite)(const char *path, void *ctx),
                             void *ctx) {
    if (!lib || !is_favorite) return;
    for (int i = 0; i < lib->count; ++i)
        lib->tracks[i].favorite = is_favorite(lib->tracks[i].path, ctx);
}

void library_set_duration(VwLibrary *lib, const char *path, int duration_ms) {
    int i = library_index_of_path(lib, path);
    if (i >= 0) lib->tracks[i].duration_ms = duration_ms;
}

// ---------------------------------------------------------------------------
// Scanning
// ---------------------------------------------------------------------------
void library_set_scan_limits(VwLibrary *lib, int max_dirs, int max_tracks) {
    if (!lib) return;
    lib->max_dirs = max_dirs > 0 ? max_dirs : VW_SCAN_MAX_DIRS;
    lib->max_tracks = max_tracks > 0 ? max_tracks : VW_SCAN_MAX_TRACKS;
}

typedef struct {
    VwLibrary *lib;
    void (*progress)(void *ctx, int found, const char *current);
    void *ctx;
    int found;
    int since_report;
    int dirs;          // directories visited so far
    int music_files;   // music files seen, including duplicates
    bool capped;       // a limit stopped the walk early
} ScanCtx;

static void scan_file(ScanCtx *sc, const FsEntry *entry) {
    if (!util_path_is_music(entry->path)) return;
    sc->music_files++;
    if (sc->lib->count >= sc->lib->max_tracks) {
        if (!sc->capped) {
            sc->capped = true;
            LOGW("library: track limit reached (%d)", sc->lib->max_tracks);
        }
        return;
    }
    if (sc->lib->count >= sc->lib->cap) {
        int cap = sc->lib->cap ? sc->lib->cap * 2 : 256;
        VwTrack *p = (VwTrack *)realloc(sc->lib->tracks, sizeof(VwTrack) * (size_t)cap);
        if (!p) return;
        sc->lib->tracks = p;
        sc->lib->cap = cap;
    }
    VwTrack *t = &sc->lib->tracks[sc->lib->count];
    memset(t, 0, sizeof *t);
    util_copy(t->path, sizeof t->path, entry->path);
    t->duration_ms = -1;

    VwTagInfo info;
    if (tags_read(entry->path, &info)) {
        util_copy(t->title, sizeof t->title, info.title);
        util_copy(t->artist, sizeof t->artist, info.artist);
        util_copy(t->album, sizeof t->album, info.album);
        util_copy(t->genre, sizeof t->genre, info.genre);
        t->track_no = info.track_no;
        t->year = info.year;
        t->duration_ms = info.duration_ms;
        tags_free(&info);
    }
    if (!t->title[0]) util_title_from_filename(entry->path, t->title, sizeof t->title);
    if (!t->artist[0]) util_copy(t->artist, sizeof t->artist, "Unknown Artist");
    if (!t->album[0]) util_copy(t->album, sizeof t->album, "Unknown Album");
    t->id = vw_path_hash(t->path);
    sc->lib->count++;
    sc->found++;
    sc->since_report++;

    if (sc->progress && sc->since_report >= 20) {
        sc->since_report = 0;
        sc->progress(sc->ctx, sc->found, t->title);
    }
}

static void scan_visit(void *ctx, const FsEntry *entry) {
    if (entry->is_dir) return;
    scan_file((ScanCtx *)ctx, entry);
}

// System folders hold no music and can contain thousands of files, so prune
// them instead of walking their whole tree on every scan.
static bool scan_descend(void *ctx, const char *path, const char *name) {
    (void)path;
    ScanCtx *sc = (ScanCtx *)ctx;
    static const char *kSkip[] = {
        "app",       "appmeta",  "sys",    "priv",     "kd",      "registry",
        "license",   "tmp",      "update", "bgdl",     "sce_sys", "cache",
        "SAVEDATA",  "GAME",     "ISO",    "WEBKIT",   "data/psp2",
    };
    for (int i = 0; i < (int)(sizeof kSkip / sizeof kSkip[0]); ++i) {
        if (str_iequals(name, kSkip[i])) return false;
    }
    if (!sc) return true;
    if (sc->dirs >= sc->lib->max_dirs) {
        if (!sc->capped) {
            sc->capped = true;
            LOGW("library: folder limit reached (%d), stopping walk", sc->lib->max_dirs);
        }
        return false;
    }
    sc->dirs++;
    return true;
}

// Two storage roots can expose the same file (or a cached index can already
// hold a path), so compare paths case-insensitively - FAT/exFAT is - and keep
// a single entry per path.
static int cmp_path(const void *a, const void *b) {
    return str_casecmp(((const VwTrack *)a)->path, ((const VwTrack *)b)->path);
}

static int dedupe_tracks(VwLibrary *lib) {
    if (!lib || lib->count < 2) return 0;
    qsort(lib->tracks, (size_t)lib->count, sizeof(VwTrack), cmp_path);
    int keep = 1;
    for (int i = 1; i < lib->count; ++i) {
        if (str_iequals(lib->tracks[i].path, lib->tracks[keep - 1].path)) {
            if (lib->tracks[i].favorite) lib->tracks[keep - 1].favorite = true;
            continue;
        }
        if (keep != i) lib->tracks[keep] = lib->tracks[i];
        keep++;
    }
    int dropped = lib->count - keep;
    lib->count = keep;
    return dropped;
}

int library_scan_dir(VwLibrary *lib, const char *root,
                     void (*progress)(void *ctx, int found, const char *current), void *ctx) {
    if (!lib || !root || !*root || !fs_is_dir(root)) return -1;

    ScanCtx sc;
    memset(&sc, 0, sizeof sc);
    sc.lib = lib;
    sc.progress = progress;
    sc.ctx = ctx;

    fs_walk_ex(root, 9, scan_descend, scan_visit, &sc);
    int dropped = dedupe_tracks(lib);
    sort_and_index(lib);
    if (dropped) LOGW("library: %s dropped %d duplicate path(s)", root, dropped);
    return sc.music_files;
}

bool library_scan(VwLibrary *lib, void (*progress)(void *ctx, int found, const char *current),
                  void *ctx) {
    if (!lib) return false;
    // Search the whole console, not one hardcoded folder: music arrives on the
    // memory card, on uma0, on imc0, through Downloads, or inside the package.
    static const char *kStorage[] = {"ux0:", "uma0:", "imc0:", "xmc0:"};

    ScanCtx sc;
    memset(&sc, 0, sizeof sc);
    sc.lib = lib;
    sc.progress = progress;
    sc.ctx = ctx;

    // Fresh scan: drop the previous index but keep the allocation.
    lib->count = 0;
    int scanned_roots = 0;
    for (int i = 0; i < (int)(sizeof kStorage / sizeof kStorage[0]); ++i) {
        if (!fs_is_dir(kStorage[i])) continue;
        scanned_roots++;
        if (progress) progress(ctx, sc.found, kStorage[i]);
        fs_walk_ex(kStorage[i], 9, scan_descend, scan_visit, &sc);
        LOGI("library: walked %s (%d dirs, %d tracks so far)", kStorage[i], sc.dirs,
             lib->count);
    }
    // Fall back to the configured root if no storage device answered.
    if (scanned_roots == 0 && fs_is_dir(lib->root)) {
        scanned_roots++;
        fs_walk_ex(lib->root, 9, scan_descend, scan_visit, &sc);
        LOGI("library: walked %s", lib->root);
    }
    int dropped = dedupe_tracks(lib);
    sort_and_index(lib);
    if (scanned_roots == 0) {
        LOGW("library: no music folder found (looked in ux0:/music and downloads)");
        return false;
    }
    // One line the log can be checked against the card: every music file seen
    // minus duplicates must equal library_count().
    LOGI("library: %d dirs, %d music files, %d duplicates dropped, %d tracks indexed%s",
         sc.dirs, sc.music_files, dropped, lib->count, sc.capped ? " (scan cap reached)" : "");
    if (sc.music_files - dropped != lib->count)
        LOGW("library: count mismatch (%d seen - %d dropped != %d)", sc.music_files, dropped,
             lib->count);
    if (progress) progress(ctx, sc.found, "Done");
    return true;
}

// ---------------------------------------------------------------------------
// Cache (compact binary, versioned)
// ---------------------------------------------------------------------------
#define CACHE_MAGIC "VWC1"

static void put_u16(FILE *f, uint16_t v) {
    fputc(v & 0xFF, f);
    fputc((v >> 8) & 0xFF, f);
}
static void put_u32(FILE *f, uint32_t v) {
    put_u16(f, (uint16_t)(v & 0xFFFF));
    put_u16(f, (uint16_t)(v >> 16));
}
static void put_str(FILE *f, const char *s, size_t max_len) {
    size_t n = s ? strlen(s) : 0;
    if (n > max_len) n = max_len;
    if (n > 65535) n = 65535;
    put_u16(f, (uint16_t)n);
    if (n) fwrite(s, 1, n, f);
}
static bool get_u16(FILE *f, uint16_t *v) {
    int a = fgetc(f), b = fgetc(f);
    if (a < 0 || b < 0) return false;
    *v = (uint16_t)(a | (b << 8));
    return true;
}
static bool get_u32(FILE *f, uint32_t *v) {
    uint16_t lo, hi;
    if (!get_u16(f, &lo) || !get_u16(f, &hi)) return false;
    *v = (uint32_t)lo | ((uint32_t)hi << 16);
    return true;
}
static bool get_str(FILE *f, char *dst, size_t cap) {
    uint16_t n = 0;
    if (!get_u16(f, &n)) return false;
    if (n >= cap) {
        // Read and discard the overflow, keep the buffer valid.
        for (uint16_t i = 0; i < n; ++i)
            if (fgetc(f) < 0) return false;
        n = (uint16_t)(cap - 1);
    }
    if (n && fread(dst, 1, n, f) != n) return false;
    dst[n] = '\0';
    return true;
}

bool library_save_cache(const VwLibrary *lib) {
    if (!lib) return false;
    char path[VW_PATH_MAX];
    fs_path_join(path, sizeof path, VW_DATA_DIR, "library.cache");
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fwrite(CACHE_MAGIC, 1, 4, f);
    put_u32(f, (uint32_t)lib->count);
    for (int i = 0; i < lib->count; ++i) {
        const VwTrack *t = &lib->tracks[i];
        put_str(f, t->path, sizeof t->path - 1);
        put_str(f, t->title, sizeof t->title - 1);
        put_str(f, t->artist, sizeof t->artist - 1);
        put_str(f, t->album, sizeof t->album - 1);
        put_str(f, t->genre, sizeof t->genre - 1);
        put_u32(f, (uint32_t)(t->duration_ms < 0 ? 0xFFFFFFFFu : (uint32_t)t->duration_ms));
        put_u16(f, (uint16_t)t->track_no);
        put_u16(f, (uint16_t)t->year);
        put_u32(f, t->id);
        fputc(t->favorite ? 1 : 0, f);
    }
    fclose(f);
    return true;
}

bool library_load_cache(VwLibrary *lib) {
    if (!lib) return false;
    char path[VW_PATH_MAX];
    fs_path_join(path, sizeof path, VW_DATA_DIR, "library.cache");
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char magic[4];
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, CACHE_MAGIC, 4) != 0) {
        fclose(f);
        return false;
    }
    uint32_t count = 0;
    if (!get_u32(f, &count) || count > (uint32_t)lib->max_tracks) {
        fclose(f);
        return false;
    }
    if (count == 0) {
        fclose(f);
        return false;
    }
    lib->tracks = (VwTrack *)calloc(count, sizeof(VwTrack));
    if (!lib->tracks) {
        fclose(f);
        return false;
    }
    lib->cap = (int)count;
    lib->count = 0;
    for (uint32_t i = 0; i < count; ++i) {
        VwTrack *t = &lib->tracks[lib->count];
        uint32_t dur = 0;
        uint16_t track_no = 0, year = 0;
        uint32_t id = 0;
        int fav = 0;
        if (!get_str(f, t->path, sizeof t->path) || !get_str(f, t->title, sizeof t->title) ||
            !get_str(f, t->artist, sizeof t->artist) || !get_str(f, t->album, sizeof t->album) ||
            !get_str(f, t->genre, sizeof t->genre) || !get_u32(f, &dur) ||
            !get_u16(f, &track_no) || !get_u16(f, &year) || !get_u32(f, &id))
            break;
        fav = fgetc(f);
        if (fav < 0) break;
        t->duration_ms = (dur == 0xFFFFFFFFu) ? -1 : (int)dur;
        t->track_no = track_no;
        t->year = year;
        t->id = id ? id : vw_path_hash(t->path);
        t->favorite = fav != 0;
        lib->count++;
    }
    fclose(f);
    if (lib->count == 0) return false;
    int dropped = dedupe_tracks(lib);
    sort_and_index(lib);
    if (dropped) LOGW("library: cache had %d duplicate path(s)", dropped);
    LOGI("library: cache loaded (%d tracks)", lib->count);
    return true;
}

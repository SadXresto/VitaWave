// VitaWave - offline music library: scan, index, cache and queries
#ifndef VW_LIBRARY_H
#define VW_LIBRARY_H

#include <stdbool.h>
#include <stdint.h>

#include "core/fs.h"

typedef struct {
    char     path[VW_PATH_MAX];
    char     title[160];
    char     artist[128];
    char     album[128];
    char     genre[64];
    int      duration_ms;    // -1 when unknown
    int      track_no;
    int      year;
    uint32_t id;             // FNV-1a of path
    bool     favorite;
} VwTrack;

typedef struct {
    char name[128];
    char artist[128];
    int  first;   // index of first track
    int  count;
    int  year;
} VwAlbum;

typedef struct {
    char name[128];
    int  first;
    int  count;
} VwArtist;

typedef struct VwLibrary VwLibrary;

VwLibrary *library_create(const char *root);
void       library_destroy(VwLibrary *lib);

const char *library_root(const VwLibrary *lib);
int         library_count(const VwLibrary *lib);
const VwTrack *library_track(const VwLibrary *lib, int index);
int         library_index_of_path(const VwLibrary *lib, const char *path);
const VwTrack *library_find_path(const VwLibrary *lib, const char *path);
uint32_t    vw_path_hash(const char *path);

// Scanning is meant for a worker thread. `progress` may be NULL.
bool library_scan(VwLibrary *lib, void (*progress)(void *ctx, int found, const char *current),
                  void *ctx);

// Scans one folder tree and appends to the library, dropping any path that is
// already indexed. Returns how many music files were seen (before de-dup),
// or -1 when `root` is not a readable folder. Used by library_scan per storage
// device and by the host tests.
int library_scan_dir(VwLibrary *lib, const char *root,
                     void (*progress)(void *ctx, int found, const char *current), void *ctx);

// Upper bounds for one whole scan: directories visited and tracks indexed.
// The defaults keep a full memory card from turning into an endless walk.
void library_set_scan_limits(VwLibrary *lib, int max_dirs, int max_tracks);
bool library_load_cache(VwLibrary *lib);
bool library_save_cache(const VwLibrary *lib);
bool library_is_empty(const VwLibrary *lib);
int64_t library_total_duration_ms(const VwLibrary *lib);

int             library_album_count(const VwLibrary *lib);
const VwAlbum  *library_album_at(const VwLibrary *lib, int index);
int             library_artist_count(const VwLibrary *lib);
const VwArtist *library_artist_at(const VwLibrary *lib, int index);

// All queries return a malloc'ed array of track indices; caller frees.
int *library_query_all(const VwLibrary *lib, int *count);
int *library_query_range(const VwLibrary *lib, int first, int count);
int *library_search(const VwLibrary *lib, const char *query, int *count);
int *library_query_favorites(const VwLibrary *lib, int *count);
// Tracks that came in through a download folder or shipped with the app.
int *library_query_downloads(const VwLibrary *lib, int *count);
int  library_download_count(const VwLibrary *lib);

void library_set_favorite(VwLibrary *lib, int index, bool favorite);
void library_apply_favorites(VwLibrary *lib, bool (*is_favorite)(const char *path, void *ctx),
                             void *ctx);
void library_set_duration(VwLibrary *lib, const char *path, int duration_ms);

#endif

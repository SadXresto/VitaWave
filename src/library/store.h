// VitaWave - persistent favourites, playlists, recently played and resume point
#ifndef VW_STORE_H
#define VW_STORE_H

#include <stdbool.h>

#include "core/fs.h"

#define VW_STORE_MAX_FAVORITES 300
#define VW_STORE_MAX_HISTORY   60
#define VW_STORE_MAX_PLAYLISTS 32
#define VW_PLAYLIST_MAX_ITEMS  500

typedef enum { VW_ENTRY_LOCAL = 0, VW_ENTRY_STREAM } VwEntryKind;

// A playable reference that survives restarts. Local entries use `path`,
// streams use `path` for the URL and keep titles for display.
typedef struct {
    char path[VW_PATH_MAX];
    char title[160];
    char artist[128];
    char album[128];
    char art_url[384];
    int  duration_ms;
    int  kind;   // VwEntryKind
} VwEntry;

typedef struct {
    char     name[64];
    VwEntry *items;
    int      count;
    int      cap;
} VwPlaylist;

typedef struct VwStore VwStore;

VwStore *store_create(void);
void     store_destroy(VwStore *st);

bool store_load(VwStore *st);
bool store_save(VwStore *st);
void store_mark_dirty(VwStore *st);
bool store_dirty(const VwStore *st);
// Saves only when something changed.
bool store_flush(VwStore *st);

// --- favourites ---------------------------------------------------------
bool store_is_favorite(const VwStore *st, const char *path);
bool store_toggle_favorite(VwStore *st, const VwEntry *entry);
int  store_favorite_count(const VwStore *st);
const VwEntry *store_favorite_at(const VwStore *st, int index);
void store_favorite_remove(VwStore *st, int index);

// --- recently played ----------------------------------------------------
void store_add_history(VwStore *st, const VwEntry *entry);
int  store_history_count(const VwStore *st);
const VwEntry *store_history_at(const VwStore *st, int index);
void store_clear_history(VwStore *st);

// --- playlists ----------------------------------------------------------
int  store_playlist_count(const VwStore *st);
VwPlaylist *store_playlist_at(VwStore *st, int index);
VwPlaylist *store_playlist_find(VwStore *st, const char *name);
VwPlaylist *store_playlist_create(VwStore *st, const char *name);
void store_playlist_delete(VwStore *st, int index);
bool store_playlist_add(VwPlaylist *pl, const VwEntry *entry);
void store_playlist_remove(VwPlaylist *pl, int index);
bool store_playlist_has(const VwPlaylist *pl, const char *path);

// --- resume -------------------------------------------------------------
void store_set_resume(VwStore *st, const VwEntry *entry, int position_ms);
bool store_get_resume(const VwStore *st, VwEntry *out_entry, int *out_position_ms);
void store_clear_resume(VwStore *st);

// Helper: fills an entry from a local path and optional metadata.
void entry_from_local(VwEntry *e, const char *path, const char *title, const char *artist,
                      const char *album, int duration_ms);

#endif

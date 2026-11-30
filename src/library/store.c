#include "library/store.h"

#include "core/log.h"
#include "core/str.h"
#include "core/util.h"
#include "platform/platform.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STORE_FILE "state.json"

struct VwStore {
    VwEntry     favorites[VW_STORE_MAX_FAVORITES];
    int         favorite_count;
    VwEntry     history[VW_STORE_MAX_HISTORY];
    int         history_count;
    VwPlaylist  playlists[VW_STORE_MAX_PLAYLISTS];
    int         playlist_count;
    VwEntry     resume_entry;
    int         resume_pos;
    bool        has_resume;
    bool        dirty;
};

static void entry_clear(VwEntry *e) { memset(e, 0, sizeof *e); }

void entry_from_local(VwEntry *e, const char *path, const char *title, const char *artist,
                      const char *album, int duration_ms) {
    entry_clear(e);
    util_copy(e->path, sizeof e->path, path ? path : "");
    util_copy(e->title, sizeof e->title, title ? title : "");
    util_copy(e->artist, sizeof e->artist, artist ? artist : "");
    util_copy(e->album, sizeof e->album, album ? album : "");
    e->duration_ms = duration_ms;
    e->kind = VW_ENTRY_LOCAL;
}

VwStore *store_create(void) {
    VwStore *st = (VwStore *)calloc(1, sizeof(VwStore));
    return st;
}

void store_destroy(VwStore *st) {
    if (!st) return;
    for (int i = 0; i < st->playlist_count; ++i) free(st->playlists[i].items);
    free(st);
}

void store_mark_dirty(VwStore *st) {
    if (st) st->dirty = true;
}
bool store_dirty(const VwStore *st) { return st ? st->dirty : false; }

static void store_path(char *out, size_t n) {
    fs_path_join(out, n, platform_data_dir(), STORE_FILE);
}

// ---------------------------------------------------------------------------
// JSON
// ---------------------------------------------------------------------------
static bool json_string(const cJSON *o, const char *key, char *out, size_t n) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    if (cJSON_IsString(v) && v->valuestring) {
        util_copy(out, n, v->valuestring);
        return true;
    }
    out[0] = '\0';
    return false;
}

static void entry_from_json(const cJSON *o, VwEntry *e) {
    entry_clear(e);
    if (!cJSON_IsObject(o)) return;
    json_string(o, "path", e->path, sizeof e->path);
    json_string(o, "title", e->title, sizeof e->title);
    json_string(o, "artist", e->artist, sizeof e->artist);
    json_string(o, "album", e->album, sizeof e->album);
    json_string(o, "art", e->art_url, sizeof e->art_url);
    const cJSON *d = cJSON_GetObjectItemCaseSensitive(o, "dur");
    if (cJSON_IsNumber(d)) e->duration_ms = (int)d->valuedouble;
    const cJSON *k = cJSON_GetObjectItemCaseSensitive(o, "kind");
    if (cJSON_IsNumber(k)) e->kind = (int)k->valuedouble;
}

bool store_load(VwStore *st) {
    if (!st) return false;
    memset(st, 0, sizeof *st);
    char path[VW_PATH_MAX];
    store_path(path, sizeof path);
    char *text = fs_read_file(path, NULL);
    if (!text) return false;
    cJSON *root = cJSON_Parse(text);
    free(text);
    if (!root) {
        LOGW("store: %s is not valid JSON, starting empty", path);
        return false;
    }

    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "favorites");
    if (cJSON_IsArray(arr)) {
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            if (st->favorite_count >= VW_STORE_MAX_FAVORITES) break;
            entry_from_json(it, &st->favorites[st->favorite_count]);
            if (st->favorites[st->favorite_count].path[0]) st->favorite_count++;
        }
    }

    arr = cJSON_GetObjectItemCaseSensitive(root, "history");
    if (cJSON_IsArray(arr)) {
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            if (st->history_count >= VW_STORE_MAX_HISTORY) break;
            entry_from_json(it, &st->history[st->history_count]);
            if (st->history[st->history_count].path[0]) st->history_count++;
        }
    }

    arr = cJSON_GetObjectItemCaseSensitive(root, "playlists");
    if (cJSON_IsArray(arr)) {
        const cJSON *pl = NULL;
        cJSON_ArrayForEach(pl, arr) {
            if (st->playlist_count >= VW_STORE_MAX_PLAYLISTS) break;
            VwPlaylist *p = &st->playlists[st->playlist_count];
            memset(p, 0, sizeof *p);
            json_string(pl, "name", p->name, sizeof p->name);
            if (!p->name[0]) util_copy(p->name, sizeof p->name, "Playlist");
            const cJSON *items = cJSON_GetObjectItemCaseSensitive(pl, "items");
            if (cJSON_IsArray(items)) {
                const cJSON *it = NULL;
                cJSON_ArrayForEach(it, items) {
                    if (p->count >= VW_PLAYLIST_MAX_ITEMS) break;
                    if (!p->items) {
                        p->cap = 16;
                        p->items = (VwEntry *)calloc((size_t)p->cap, sizeof(VwEntry));
                        if (!p->items) break;
                    }
                    if (p->count == p->cap) {
                        int cap = p->cap * 2;
                        VwEntry *grown = (VwEntry *)realloc(p->items, sizeof(VwEntry) * (size_t)cap);
                        if (!grown) break;
                        p->items = grown;
                        p->cap = cap;
                    }
                    entry_from_json(it, &p->items[p->count]);
                    if (p->items[p->count].path[0]) p->count++;
                }
            }
            st->playlist_count++;
        }
    }

    const cJSON *res = cJSON_GetObjectItemCaseSensitive(root, "resume");
    if (cJSON_IsObject(res)) {
        entry_from_json(cJSON_GetObjectItemCaseSensitive(res, "entry"), &st->resume_entry);
        const cJSON *pos = cJSON_GetObjectItemCaseSensitive(res, "pos");
        if (cJSON_IsNumber(pos)) st->resume_pos = (int)pos->valuedouble;
        st->has_resume = st->resume_entry.path[0] != '\0';
    }

    cJSON_Delete(root);
    st->dirty = false;
    LOGI("store loaded: %d favourites, %d playlists, %d history", st->favorite_count,
         st->playlist_count, st->history_count);
    return true;
}

bool store_save(VwStore *st) {
    if (!st) return false;
    cJSON *root = cJSON_CreateObject();
    if (!root) return false;

    cJSON *favs = cJSON_CreateArray();
    for (int i = 0; i < st->favorite_count; ++i) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "path", st->favorites[i].path);
        if (st->favorites[i].title[0])
            cJSON_AddStringToObject(o, "title", st->favorites[i].title);
        if (st->favorites[i].artist[0])
            cJSON_AddStringToObject(o, "artist", st->favorites[i].artist);
        if (st->favorites[i].album[0])
            cJSON_AddStringToObject(o, "album", st->favorites[i].album);
        if (st->favorites[i].art_url[0])
            cJSON_AddStringToObject(o, "art", st->favorites[i].art_url);
        if (st->favorites[i].duration_ms)
            cJSON_AddNumberToObject(o, "dur", st->favorites[i].duration_ms);
        cJSON_AddNumberToObject(o, "kind", st->favorites[i].kind);
        cJSON_AddItemToArray(favs, o);
    }
    cJSON_AddItemToObject(root, "favorites", favs);

    cJSON *hist = cJSON_CreateArray();
    for (int i = 0; i < st->history_count; ++i) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "path", st->history[i].path);
        if (st->history[i].title[0]) cJSON_AddStringToObject(o, "title", st->history[i].title);
        if (st->history[i].artist[0]) cJSON_AddStringToObject(o, "artist", st->history[i].artist);
        if (st->history[i].art_url[0]) cJSON_AddStringToObject(o, "art", st->history[i].art_url);
        if (st->history[i].duration_ms)
            cJSON_AddNumberToObject(o, "dur", st->history[i].duration_ms);
        cJSON_AddNumberToObject(o, "kind", st->history[i].kind);
        cJSON_AddItemToArray(hist, o);
    }
    cJSON_AddItemToObject(root, "history", hist);

    cJSON *pls = cJSON_CreateArray();
    for (int i = 0; i < st->playlist_count; ++i) {
        cJSON *pl = cJSON_CreateObject();
        cJSON_AddStringToObject(pl, "name", st->playlists[i].name);
        cJSON *items = cJSON_CreateArray();
        for (int j = 0; j < st->playlists[i].count; ++j) {
            const VwEntry *e = &st->playlists[i].items[j];
            cJSON *o = cJSON_CreateObject();
            cJSON_AddStringToObject(o, "path", e->path);
            if (e->title[0]) cJSON_AddStringToObject(o, "title", e->title);
            if (e->artist[0]) cJSON_AddStringToObject(o, "artist", e->artist);
            if (e->album[0]) cJSON_AddStringToObject(o, "album", e->album);
            if (e->art_url[0]) cJSON_AddStringToObject(o, "art", e->art_url);
            if (e->duration_ms) cJSON_AddNumberToObject(o, "dur", e->duration_ms);
            cJSON_AddNumberToObject(o, "kind", e->kind);
            cJSON_AddItemToArray(items, o);
        }
        cJSON_AddItemToObject(pl, "items", items);
        cJSON_AddItemToArray(pls, pl);
    }
    cJSON_AddItemToObject(root, "playlists", pls);

    if (st->has_resume) {
        cJSON *res = cJSON_CreateObject();
        cJSON *entry = cJSON_CreateObject();
        cJSON_AddStringToObject(entry, "path", st->resume_entry.path);
        if (st->resume_entry.title[0])
            cJSON_AddStringToObject(entry, "title", st->resume_entry.title);
        if (st->resume_entry.artist[0])
            cJSON_AddStringToObject(entry, "artist", st->resume_entry.artist);
        cJSON_AddNumberToObject(entry, "kind", st->resume_entry.kind);
        cJSON_AddItemToObject(res, "entry", entry);
        cJSON_AddNumberToObject(res, "pos", st->resume_pos);
        cJSON_AddItemToObject(root, "resume", res);
    }

    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!text) return false;
    char path[VW_PATH_MAX];
    store_path(path, sizeof path);
    fs_mkdir_p(platform_data_dir());
    bool ok = fs_write_text_atomic(path, text);
    free(text);
    if (!ok) {
        LOGE("store: could not write %s", path);
        return false;
    }
    st->dirty = false;
    return true;
}

bool store_flush(VwStore *st) { return (st && st->dirty) ? store_save(st) : true; }

// ---------------------------------------------------------------------------
// Favourites
// ---------------------------------------------------------------------------
bool store_is_favorite(const VwStore *st, const char *path) {
    if (!st || !path || !*path) return false;
    for (int i = 0; i < st->favorite_count; ++i)
        if (strcmp(st->favorites[i].path, path) == 0) return true;
    return false;
}

bool store_toggle_favorite(VwStore *st, const VwEntry *entry) {
    if (!st || !entry || !entry->path[0]) return false;
    for (int i = 0; i < st->favorite_count; ++i) {
        if (strcmp(st->favorites[i].path, entry->path) == 0) {
            memmove(&st->favorites[i], &st->favorites[i + 1],
                    sizeof(VwEntry) * (size_t)(st->favorite_count - i - 1));
            st->favorite_count--;
            st->dirty = true;
            return false;
        }
    }
    if (st->favorite_count >= VW_STORE_MAX_FAVORITES) return false;
    st->favorites[st->favorite_count++] = *entry;
    st->dirty = true;
    return true;
}

int store_favorite_count(const VwStore *st) { return st ? st->favorite_count : 0; }

const VwEntry *store_favorite_at(const VwStore *st, int index) {
    if (!st || index < 0 || index >= st->favorite_count) return NULL;
    return &st->favorites[index];
}

void store_favorite_remove(VwStore *st, int index) {
    if (!st || index < 0 || index >= st->favorite_count) return;
    memmove(&st->favorites[index], &st->favorites[index + 1],
            sizeof(VwEntry) * (size_t)(st->favorite_count - index - 1));
    st->favorite_count--;
    st->dirty = true;
}

// ---------------------------------------------------------------------------
// History
// ---------------------------------------------------------------------------
void store_add_history(VwStore *st, const VwEntry *entry) {
    if (!st || !entry || !entry->path[0]) return;
    for (int i = 0; i < st->history_count; ++i) {
        if (strcmp(st->history[i].path, entry->path) == 0) {
            memmove(&st->history[i], &st->history[i + 1],
                    sizeof(VwEntry) * (size_t)(st->history_count - i - 1));
            st->history_count--;
            break;
        }
    }
    if (st->history_count >= VW_STORE_MAX_HISTORY) {
        // Drop the oldest entry, keeping the newest at index 0.
        memmove(&st->history[0], &st->history[1],
                sizeof(VwEntry) * (size_t)(VW_STORE_MAX_HISTORY - 1));
        st->history_count = VW_STORE_MAX_HISTORY - 1;
    }
    memmove(&st->history[1], &st->history[0], sizeof(VwEntry) * (size_t)st->history_count);
    st->history[0] = *entry;
    st->history_count++;
    st->dirty = true;
}

int store_history_count(const VwStore *st) { return st ? st->history_count : 0; }

const VwEntry *store_history_at(const VwStore *st, int index) {
    if (!st || index < 0 || index >= st->history_count) return NULL;
    return &st->history[index];
}

void store_clear_history(VwStore *st) {
    if (!st) return;
    memset(st->history, 0, sizeof st->history);
    st->history_count = 0;
    st->dirty = true;
}

// ---------------------------------------------------------------------------
// Playlists
// ---------------------------------------------------------------------------
int store_playlist_count(const VwStore *st) { return st ? st->playlist_count : 0; }

VwPlaylist *store_playlist_at(VwStore *st, int index) {
    if (!st || index < 0 || index >= st->playlist_count) return NULL;
    return &st->playlists[index];
}

VwPlaylist *store_playlist_find(VwStore *st, const char *name) {
    if (!st || !name) return NULL;
    for (int i = 0; i < st->playlist_count; ++i)
        if (str_iequals(st->playlists[i].name, name)) return &st->playlists[i];
    return NULL;
}

VwPlaylist *store_playlist_create(VwStore *st, const char *name) {
    if (!st || !name || !*name) return NULL;
    if (st->playlist_count >= VW_STORE_MAX_PLAYLISTS) return NULL;
    VwPlaylist *existing = store_playlist_find(st, name);
    if (existing) return existing;
    VwPlaylist *p = &st->playlists[st->playlist_count++];
    memset(p, 0, sizeof *p);
    util_copy(p->name, sizeof p->name, name);
    st->dirty = true;
    return p;
}

void store_playlist_delete(VwStore *st, int index) {
    if (!st || index < 0 || index >= st->playlist_count) return;
    free(st->playlists[index].items);
    memmove(&st->playlists[index], &st->playlists[index + 1],
            sizeof(VwPlaylist) * (size_t)(st->playlist_count - index - 1));
    st->playlist_count--;
    st->dirty = true;
}

bool store_playlist_has(const VwPlaylist *pl, const char *path) {
    if (!pl || !path) return false;
    for (int i = 0; i < pl->count; ++i)
        if (strcmp(pl->items[i].path, path) == 0) return true;
    return false;
}

bool store_playlist_add(VwPlaylist *pl, const VwEntry *entry) {
    if (!pl || !entry || !entry->path[0]) return false;
    if (pl->count >= VW_PLAYLIST_MAX_ITEMS) return false;
    if (store_playlist_has(pl, entry->path)) return true;
    if (!pl->items) {
        pl->cap = 16;
        pl->items = (VwEntry *)calloc((size_t)pl->cap, sizeof(VwEntry));
        if (!pl->items) return false;
    }
    if (pl->count == pl->cap) {
        int cap = pl->cap * 2;
        VwEntry *grown = (VwEntry *)realloc(pl->items, sizeof(VwEntry) * (size_t)cap);
        if (!grown) return false;
        pl->items = grown;
        pl->cap = cap;
    }
    pl->items[pl->count++] = *entry;
    return true;
}

void store_playlist_remove(VwPlaylist *pl, int index) {
    if (!pl || index < 0 || index >= pl->count) return;
    memmove(&pl->items[index], &pl->items[index + 1],
            sizeof(VwEntry) * (size_t)(pl->count - index - 1));
    pl->count--;
}

// ---------------------------------------------------------------------------
// Resume
// ---------------------------------------------------------------------------
void store_set_resume(VwStore *st, const VwEntry *entry, int position_ms) {
    if (!st || !entry) return;
    st->resume_entry = *entry;
    st->resume_pos = position_ms < 0 ? 0 : position_ms;
    st->has_resume = entry->path[0] != '\0';
    st->dirty = true;
}

bool store_get_resume(const VwStore *st, VwEntry *out_entry, int *out_position_ms) {
    if (!st || !st->has_resume) return false;
    if (out_entry) *out_entry = st->resume_entry;
    if (out_position_ms) *out_position_ms = st->resume_pos;
    return true;
}

void store_clear_resume(VwStore *st) {
    if (!st) return;
    entry_clear(&st->resume_entry);
    st->resume_pos = 0;
    st->has_resume = false;
    st->dirty = true;
}

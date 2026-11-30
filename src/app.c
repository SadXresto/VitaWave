#include "app.h"

#include "core/log.h"
#include "core/str.h"
#include "core/util.h"
#include "platform/ime.h"
#include "platform/platform.h"
#include "ui/artwork.h"
#include "ui/draw.h"
#include "ui/font.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MUSIC_ROOT "ux0:/music"

static uint32_t s_last_generation;
static float    s_last_note_sec;
static bool     s_have_note;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
void app_toast(App *app, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(app->toast, sizeof app->toast, fmt, ap);
    va_end(ap);
    app->toast_t = 3.2f;
}

void app_save_settings(App *app) {
    settings_save(&app->settings);
}

void app_entry_from_track(const VwTrack *t, VwEntry *out) {
    memset(out, 0, sizeof *out);
    entry_from_local(out, t->path, t->title, t->artist, t->album, t->duration_ms);
    out->kind = VW_ENTRY_LOCAL;
    util_copy(out->art_url, sizeof out->art_url, t->path);
}

static void player_item_from_entry(VwPlayerItem *it, const VwEntry *e) {
    memset(it, 0, sizeof *it);
    it->url = str_dup(e->path);
    it->title = str_dup(e->title[0] ? e->title : util_basename(e->path));
    it->artist = str_dup(e->artist);
    it->album = str_dup(e->album);
    it->art_url = e->art_url[0] ? str_dup(e->art_url) : NULL;
    it->duration_ms = e->duration_ms;
    it->kind = (e->kind == VW_ENTRY_STREAM) ? VW_ITEM_STREAM : VW_ITEM_LOCAL;
}

static void free_items(VwPlayerItem *items, int count) {
    for (int i = 0; i < count; ++i) {
        free(items[i].url);
        free(items[i].title);
        free(items[i].artist);
        free(items[i].album);
        free(items[i].art_url);
        free(items[i].subtitle);
    }
    free(items);
}

// ---------------------------------------------------------------------------
// Background jobs
// ---------------------------------------------------------------------------
typedef struct {
    App         *app;
    VwOnlineList *list;
    int          kind;
    int          genre;
    int          keep_focus;
    char         query[96];
    char         ident[96];
} OnlineJob;

enum {
    LOAD_RADIO_TOP = 0,
    LOAD_RADIO_GENRE,
    LOAD_RADIO_SEARCH,
    LOAD_AUDIUS_TRENDING,
    LOAD_AUDIUS_SEARCH,
    LOAD_ARCHIVE_SEARCH,
    LOAD_ARCHIVE_ALBUM,
    LOAD_JAMENDO_SEARCH
};

static void online_job_run(void *ctx) {
    OnlineJob *j = (OnlineJob *)ctx;
    switch (j->kind) {
    case LOAD_RADIO_TOP: radio_top(j->list, 60); break;
    case LOAD_RADIO_GENRE: radio_by_genre(j->list, j->genre, 60); break;
    case LOAD_RADIO_SEARCH: radio_search(j->list, j->query, 50); break;
    case LOAD_AUDIUS_TRENDING: audius_trending(j->list, 40); break;
    case LOAD_AUDIUS_SEARCH: audius_search(j->list, j->query, 30); break;
    case LOAD_ARCHIVE_SEARCH: archive_search(j->list, j->query, 24); break;
    case LOAD_ARCHIVE_ALBUM: archive_tracks(j->list, j->ident); break;
    default: break;
    }
}

static void online_job_deliver(void *ctx) {
    OnlineJob *j = (OnlineJob *)ctx;
    App *a = j->app;
    if (a->on_list) online_list_free(a->on_list);
    a->on_list = j->list;
    j->list = NULL;
    a->on_loading = false;
    a->on_focus = j->keep_focus;
    a->on_scroll = 0;
    util_copy(a->on_title, sizeof a->on_title,
              a->on_list && a->on_list->title[0] ? a->on_list->title : "Online");
    if (a->on_list && !a->on_list->ok && a->on_list->error[0])
        app_toast(a, "%s", a->on_list->error);
    if (a->on_list && a->on_list->ok && a->on_list->count == 0)
        app_toast(a, "No results from this source");
    a->lib_revision++;   // reuse as a generic "data changed" tick for redraws
    free(j);
}

static OnlineJob *online_job_new(App *a, int kind) {
    OnlineJob *j = (OnlineJob *)calloc(1, sizeof *j);
    if (!j) return NULL;
    j->app = a;
    j->kind = kind;
    j->list = online_list_create();
    if (!j->list) {
        free(j);
        return NULL;
    }
    return j;
}

static bool online_job_submit(App *a, OnlineJob *j) {
    if (!j) return false;
    if (a->on_task && !task_poll_and_release(&a->on_task)) {
        // A request is still in flight. Freeing it here would pull the task
        // struct out from under a worker, so drop the new request instead.
        online_list_free(j->list);
        free(j);
        app_toast(a, "Still loading, one moment...");
        return false;
    }
    j->keep_focus = a->on_focus > 0 ? a->on_focus : 1;
    a->on_loading = true;
    a->on_task = task_submit(j, online_job_run, online_job_deliver, "vw-online");
    if (!a->on_task) {
        online_list_free(j->list);
        free(j);
        a->on_loading = false;
        app_toast(a, "Could not start network task");
        return false;
    }
    return true;
}

void app_online_load(App *a, int section, const char *query) {
    if (!platform_network_connected()) {
        app_toast(a, "No network connection");
        return;
    }
    a->on_section = section;
    a->on_loading_section = section;
    int kind = LOAD_AUDIUS_TRENDING;
    if (section == ON_SECTION_RADIO)
        kind = (query && query[0]) ? LOAD_RADIO_SEARCH : LOAD_RADIO_TOP;
    else if (section == ON_SECTION_AUDIUS)
        kind = (query && query[0]) ? LOAD_AUDIUS_SEARCH : LOAD_AUDIUS_TRENDING;
    else if (section == ON_SECTION_ARCHIVE)
        kind = LOAD_ARCHIVE_SEARCH;
    else if (section == ON_SECTION_JAMENDO)
        kind = LOAD_JAMENDO_SEARCH;

    OnlineJob *j = online_job_new(a, kind);
    if (!j) return;
    if (query) util_copy(j->query, sizeof j->query, query);
    if (kind == LOAD_JAMENDO_SEARCH) {
        if (!a->settings.jamendo_client_id[0]) {
            online_list_free(j->list);
            free(j);
            app_toast(a, "Add a Jamendo client ID in Settings");
            return;
        }
    }
    online_job_submit(a, j);
}

void app_online_load_genre(App *a, int genre) {
    if (!platform_network_connected()) {
        app_toast(a, "No network connection");
        return;
    }
    OnlineJob *j = online_job_new(a, LOAD_RADIO_GENRE);
    if (!j) return;
    j->genre = genre;
    online_job_submit(a, j);
}

void app_online_load_album(App *a, const char *identifier) {
    if (!platform_network_connected()) {
        app_toast(a, "No network connection");
        return;
    }
    OnlineJob *j = online_job_new(a, LOAD_ARCHIVE_ALBUM);
    if (!j) return;
    util_copy(j->ident, sizeof j->ident, identifier);
    online_job_submit(a, j);
}

// --- search ---------------------------------------------------------------
typedef struct {
    App           *app;
    VwOnlineList  *list;
    int           *local;
    int            local_count;
    char           query[96];
} SearchJob;

static void search_job_run(void *ctx) {
    SearchJob *j = (SearchJob *)ctx;
    if (platform_network_connected()) {
        audius_search(j->list, j->query, 20);
        VwOnlineList *radio = online_list_create();
        if (radio) {
            if (radio_search(radio, j->query, 20)) {
                for (int i = 0; i < radio->count; ++i) online_list_add(j->list, &radio->items[i]);
            }
            online_list_free(radio);
        }
    }
    j->local = library_search(j->app->library, j->query, &j->local_count);
}

static void search_job_deliver(void *ctx) {
    SearchJob *j = (SearchJob *)ctx;
    App *a = j->app;
    if (a->search_list) online_list_free(a->search_list);
    a->search_list = j->list;
    free(a->search_local);
    a->search_local = j->local;
    a->search_local_count = j->local_count;
    a->search_loading = false;
    a->search_loaded = true;
    a->search_focus = 0;
    a->search_scroll = 0;
    j->list = NULL;
    j->local = NULL;
    free(j);
}

void app_search_run(App *a) {
    util_trim(a->search_query);
    if (!a->search_query[0]) {
        app_toast(a, "Type something to search");
        return;
    }
    if (a->scan_running) {
        app_toast(a, "Library is still scanning");
        return;
    }
    SearchJob *j = (SearchJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->app = a;
    j->list = online_list_create();
    if (!j->list) {
        free(j);
        return;
    }
    util_copy(j->query, sizeof j->query, a->search_query);
    if (a->search_task && !task_poll_and_release(&a->search_task)) {
        online_list_free(j->list);
        free(j);
        app_toast(a, "Search already running");
        return;
    }
    a->search_loading = true;
    a->search_loaded = false;
    a->search_task = task_submit(j, search_job_run, search_job_deliver, "vw-search");
    if (!a->search_task) {
        online_list_free(j->list);
        free(j);
        a->search_loading = false;
        app_toast(a, "Could not start search");
    }
}

// --- library scan ---------------------------------------------------------
typedef struct {
    App *app;
} ScanJob;

static void scan_progress_cb(void *ctx, int found, const char *current) {
    App *a = (App *)ctx;
    a->scan_found = found;
    if (current) util_copy(a->scan_label, sizeof a->scan_label, util_basename(current));
}

static void scan_run(void *ctx) {
    ScanJob *j = (ScanJob *)ctx;
    library_scan(j->app->library, scan_progress_cb, j->app);
}

static bool fav_lookup(const char *path, void *ctx) {
    return store_is_favorite((VwStore *)ctx, path);
}

static void scan_deliver(void *ctx) {
    ScanJob *j = (ScanJob *)ctx;
    App *a = j->app;
    a->scan_running = false;
    library_apply_favorites(a->library, fav_lookup, a->store);
    library_save_cache(a->library);
    free(a->lib_items);    // rebuilt lazily by the library screen
    a->lib_items = NULL;
    a->lib_item_count = 0;
    a->lib_revision++;
    app_toast(a, "Library ready: %d tracks", library_count(a->library));
    free(j);
}

void app_start_scan(App *a) {
    if (a->scan_running) {
        app_toast(a, "Already scanning");
        return;
    }
    ScanJob *j = (ScanJob *)calloc(1, sizeof *j);
    if (!j) return;
    j->app = a;
    a->scan_found = 0;
    a->scan_running = true;
    util_copy(a->scan_label, sizeof a->scan_label, "Preparing");
    a->scan_task = task_submit(j, scan_run, scan_deliver, "vw-scan");
    if (!a->scan_task) {
        a->scan_running = false;
        free(j);
        app_toast(a, "Could not start the scanner");
    }
}

// ---------------------------------------------------------------------------
// Playback
// ---------------------------------------------------------------------------
void app_play_entry(App *a, const VwEntry *entry, const VwEntry *queue, int count, int start,
                    const char *queue_name) {
    (void)entry;
    if (!queue || count <= 0) return;
    VwPlayerItem *items = (VwPlayerItem *)calloc((size_t)count, sizeof *items);
    if (!items) {
        app_toast(a, "Out of memory");
        return;
    }
    for (int i = 0; i < count; ++i) player_item_from_entry(&items[i], &queue[i]);
    if (start < 0) start = 0;
    if (start >= count) start = count - 1;
    player_set_queue(a->player, items, count, start, queue_name ? queue_name : "Queue");
    free_items(items, count);
    player_play(a->player);
    s_have_note = false;
}

void app_play_library(App *a, const int *indices, int count, int start, const char *queue_name) {
    if (!indices || count <= 0) return;
    VwEntry *entries = (VwEntry *)calloc((size_t)count, sizeof *entries);
    if (!entries) {
        app_toast(a, "Out of memory");
        return;
    }
    int n = 0;
    for (int i = 0; i < count; ++i) {
        const VwTrack *t = library_track(a->library, indices[i]);
        if (!t) continue;
        app_entry_from_track(t, &entries[n++]);
    }
    if (n > 0) app_play_entry(a, &entries[start], entries, n, start, queue_name);
    free(entries);
}

void app_play_track_now(App *a, const VwTrack *track, int start_in_library) {
    if (!track) return;
    VwEntry e;
    app_entry_from_track(track, &e);
    int *indices = library_query_all(a->library, NULL);
    int   total = library_count(a->library);
    if (indices && total > 0) {
        app_play_library(a, indices, total, util_clampi(start_in_library, 0, total - 1), "Library");
        free(indices);
    } else {
        app_play_entry(a, &e, &e, 1, 0, "Library");
    }
}

void app_play_online(App *a, const VwOnlineList *list, int start) {
    if (!list || list->count <= 0) return;
    if (start < 0) start = 0;
    if (start >= list->count) start = list->count - 1;
    VwPlayerItem *items = (VwPlayerItem *)calloc((size_t)list->count, sizeof *items);
    if (!items) {
        app_toast(a, "Out of memory");
        return;
    }
    for (int i = 0; i < list->count; ++i) {
        const VwOnlineItem *src = &list->items[i];
        VwPlayerItem *it = &items[i];
        it->url = str_dup(src->stream_url);
        it->title = str_dup(src->title[0] ? src->title : "Stream");
        it->artist = str_dup(src->artist);
        it->album = src->subtitle[0] ? str_dup(src->subtitle) : NULL;
        it->subtitle = str_dup(src->subtitle);
        it->art_url = src->art_url[0] ? str_dup(src->art_url) : NULL;
        it->duration_ms = src->duration_ms;
        it->kind = VW_ITEM_STREAM;
    }
    player_set_queue(a->player, items, list->count, start, list->title);
    free_items(items, list->count);
    player_play(a->player);
    s_have_note = false;
}

VwEntry app_current_entry(App *a, bool *valid) {
    VwEntry e;
    memset(&e, 0, sizeof e);
    const VwPlayerItem *it = player_current_item(a->player);
    if (!it || !it->url) {
        if (valid) *valid = false;
        return e;
    }
    util_copy(e.path, sizeof e.path, it->url);
    util_copy(e.title, sizeof e.title, it->title ? it->title : "");
    util_copy(e.artist, sizeof e.artist, it->artist ? it->artist : "");
    util_copy(e.album, sizeof e.album, it->album ? it->album : "");
    util_copy(e.art_url, sizeof e.art_url, it->art_url ? it->art_url : "");
    e.duration_ms = it->duration_ms;
    e.kind = (it->kind == VW_ITEM_STREAM) ? VW_ENTRY_STREAM : VW_ENTRY_LOCAL;
    if (valid) *valid = true;
    return e;
}

void app_note_playing(App *a) {
    const VwPlayerItem *it = player_current_item(a->player);
    if (!it || !it->url) return;
    uint32_t gen = player_generation(a->player);
    VwPlayerState st = player_state(a->player);
    if (st != VW_PLAYER_PLAYING && st != VW_PLAYER_PAUSED && st != VW_PLAYER_LOADING) return;
    if (!s_have_note || gen != s_last_generation) {
        bool valid = false;
        VwEntry e = app_current_entry(a, &valid);
        if (valid) {
            store_add_history(a->store, &e);
            store_mark_dirty(a->store);
        }
        s_last_generation = gen;
        s_have_note = true;
        s_last_note_sec = a->time;
    } else if (a->time - s_last_note_sec > 5.f) {
        bool valid = false;
        VwEntry e = app_current_entry(a, &valid);
        if (valid) store_set_resume(a->store, &e, (int)player_position_ms(a->player));
        s_last_note_sec = a->time;
    }
}

// ---------------------------------------------------------------------------
// Playlists
// ---------------------------------------------------------------------------
void app_add_current_to_playlist(App *a, int playlist_index) {
    bool valid = false;
    VwEntry e = app_current_entry(a, &valid);
    if (!valid) {
        app_toast(a, "Nothing is playing");
        return;
    }
    VwPlaylist *pl = store_playlist_at(a->store, playlist_index);
    if (!pl) return;
    if (store_playlist_has(pl, e.path)) {
        app_toast(a, "Already in %s", pl->name);
        return;
    }
    if (store_playlist_add(pl, &e)) {
        store_mark_dirty(a->store);
        app_toast(a, "Added to %s", pl->name);
    } else {
        app_toast(a, "Playlist is full");
    }
}

void app_add_entry_to_playlist(App *a, const VwEntry *entry) {
    if (!entry) return;
    int idx = a->picker_playlist;
    VwPlaylist *pl = store_playlist_at(a->store, idx);
    if (!pl) return;
    if (store_playlist_has(pl, entry->path)) {
        app_toast(a, "Already in %s", pl->name);
        return;
    }
    if (store_playlist_add(pl, entry)) {
        store_mark_dirty(a->store);
        app_toast(a, "Added to %s", pl->name);
    }
}

// ---------------------------------------------------------------------------
// Text input
// ---------------------------------------------------------------------------
static const char *input_title(int target) {
    switch (target) {
    case INPUT_JAMENDO: return "Jamendo client ID";
    case INPUT_STREAM_URL: return "Stream URL";
    case INPUT_ONLINE_QUERY: return "Search this source";
    default: return "Search";
    }
}

void app_open_input(App *a, int target, const char *initial) {
    a->input_target = target;
    a->input_buf[0] = '\0';
    if (initial) util_copy(a->input_buf, sizeof a->input_buf, initial);
    // Hand text entry to the console's own keyboard: localised, full character
    // set, and it costs nothing to draw.
    if (!ime_open(input_title(target), a->input_buf, APP_MAX_INPUT - 1))
        app_toast(a, "Could not open the keyboard");
}

void app_submit_input(App *a) {
    util_trim(a->input_buf);
    switch (a->input_target) {
    case INPUT_SEARCH:
        util_copy(a->search_query, sizeof a->search_query, a->input_buf);
        a->tab = TAB_SEARCH;
        app_search_run(a);
        break;
    case INPUT_JAMENDO: {
        util_copy(a->settings.jamendo_client_id, sizeof a->settings.jamendo_client_id,
                  a->input_buf);
        settings_save(&a->settings);
        app_toast(a, a->input_buf[0] ? "Jamendo client ID saved" : "Jamendo ID cleared");
        break;
    }
    case INPUT_ONLINE_QUERY: {
        util_copy(a->on_query, sizeof a->on_query, a->input_buf);
        a->on_focus = 1;
        if (a->on_section == ON_SECTION_JAMENDO)
            app_online_load(a, ON_SECTION_JAMENDO, a->on_query);
        else if (a->on_section == ON_SECTION_ARCHIVE)
            app_online_load(a, ON_SECTION_ARCHIVE, a->on_query);
        else if (a->on_section == ON_SECTION_RADIO)
            app_online_load(a, ON_SECTION_RADIO, a->on_query);
        else
            app_online_load(a, ON_SECTION_AUDIUS, a->on_query);
        break;
    }
    case INPUT_STREAM_URL: {
        if (!a->input_buf[0]) break;
        VwOnlineList *list = online_list_create();
        if (!list) break;
        if (online_direct_stream(list, a->input_buf, "Custom stream")) {
            app_play_online(a, list, 0);
            a->tab = TAB_ONLINE;
            app_toast(a, "Opening stream");
        } else {
            app_toast(a, "That does not look like an http(s) stream URL");
        }
        online_list_free(list);
        break;
    }
    default: break;
    }
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------
App *app_create(void) {
    App *a = (App *)calloc(1, sizeof *a);
    if (!a) return NULL;

    settings_defaults(&a->settings);
    settings_load(&a->settings);

    a->store = store_create();
    if (a->store) store_load(a->store);

    a->library = library_create(MUSIC_ROOT);
    if (a->library) {
        library_load_cache(a->library);
        if (a->store) library_apply_favorites(a->library, fav_lookup, a->store);
    }

    a->player = player_create();
    if (a->player) {
        player_set_volume(a->player, a->settings.volume);
        player_set_repeat(a->player, (VwRepeatMode)util_clampi(a->settings.repeat, 0, 2));
        player_set_shuffle(a->player, a->settings.shuffle);
    }

    a->on_list = online_list_create();
    a->search_list = online_list_create();

    a->tab = util_clampi(a->settings.last_tab, 0, TAB_COUNT - 1);
    a->overlay = OV_NONE;
    a->lib_detail = -1;
    a->pl_open = -1;
    a->on_radio_view = 0;
    a->search_query[0] = '\0';
    a->running = true;

    for (int i = 0; i < TAB_COUNT; ++i) a->focus[i] = 0;

    // Scan on its own when there is nothing indexed yet. A rescan while the
    // library screen is reading the index races the worker thread, so explicit
    // rescans stay user-driven.
    if (a->library && library_is_empty(a->library) && a->settings.scan_on_start) app_start_scan(a);

    LOGI("app created: %d cached tracks", a->library ? library_count(a->library) : 0);
    return a;
}

void app_shutdown_save(App *a) {
    if (!a) return;
    if (a->player) {
        VwPlayerState st = player_state(a->player);
        if (st == VW_PLAYER_PLAYING || st == VW_PLAYER_PAUSED) {
            bool valid = false;
            VwEntry e = app_current_entry(a, &valid);
            if (valid) {
                store_set_resume(a->store, &e, (int)player_position_ms(a->player));
                store_mark_dirty(a->store);
            }
        }
        player_stop(a->player);
    }
    a->settings.last_tab = a->tab;
    settings_save(&a->settings);
    if (a->store) store_flush(a->store);
}

void app_destroy(App *a) {
    if (!a) return;
    app_shutdown_save(a);
    if (a->store) store_destroy(a->store);
    // Task handles are intentionally not released: a worker may still be inside
    // a blocking network call, and the process exits right after this. The OS
    // reclaims the threads and their memory.
    a->scan_task = NULL;
    a->on_task = NULL;
    a->search_task = NULL;
    free(a->search_local);
    if (a->on_list) online_list_free(a->on_list);
    if (a->search_list) online_list_free(a->search_list);
    if (a->lib_items) free(a->lib_items);
    if (a->player) player_destroy(a->player);
    if (a->library) library_destroy(a->library);
    free(a);
}

bool app_is_running(const App *a) { return a && a->running; }
void app_request_quit(App *a) {
    if (a) a->running = false;
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
static void stick_to_dpad(App *a) {
    static float cd_x = 0.f, cd_y = 0.f;
    float dt = a->dt;
    if (cd_x > 0.f) cd_x -= dt;
    if (cd_y > 0.f) cd_y -= dt;
    float ax = a->in.nav_x < 0.f ? -a->in.nav_x : a->in.nav_x;
    float ay = a->in.nav_y < 0.f ? -a->in.nav_y : a->in.nav_y;
    if (ax < 0.55f) cd_x = 0.f;
    if (ay < 0.55f) cd_y = 0.f;
    if (ax > 0.55f && cd_x <= 0.f) {
        VwButton b = a->in.nav_x < 0.f ? VW_BTN_LEFT : VW_BTN_RIGHT;
        a->in.repeated[b] = true;
        cd_x = 0.22f;
    }
    if (ay > 0.55f && cd_y <= 0.f) {
        VwButton b = a->in.nav_y < 0.f ? VW_BTN_UP : VW_BTN_DOWN;
        a->in.repeated[b] = true;
        cd_y = 0.20f;
    }
}

static void consume(App *a, VwButton b) {
    a->in.pressed[b] = false;
    a->in.repeated[b] = false;
}

void overlay_now_playing_input(App *a);
void overlay_menu_input(App *a);
void overlay_queue_input(App *a);
void overlay_quit_input(App *a);
void overlay_picker_input(App *a);

static void dispatch_screen(App *a) {
    switch (a->tab) {
    case TAB_HOME: screen_home_input(a); break;
    case TAB_ONLINE: screen_online_input(a); break;
    case TAB_LIBRARY: screen_library_input(a); break;
    case TAB_SEARCH: screen_search_input(a); break;
    case TAB_PLAYLISTS: screen_playlists_input(a); break;
    case TAB_FAVORITES: screen_favorites_input(a); break;
    case TAB_SETTINGS: screen_settings_input(a); break;
    default: break;
    }
}

static void dispatch_overlay(App *a) {
    switch (a->overlay) {
    case OV_NOW_PLAYING: overlay_now_playing_input(a); break;
    case OV_MENU: overlay_menu_input(a); break;
    case OV_QUEUE: overlay_queue_input(a); break;
    case OV_QUIT: overlay_quit_input(a); break;
    case OV_PLAYLIST_PICKER: overlay_picker_input(a); break;
    default: break;
    }
}

static void handle_sidebar_touch(App *a) {
    if (!a->in.touch_pressed) return;
    float tx = a->in.touch_x, ty = a->in.touch_y;
    if (tx > VW_SIDEBAR_W) return;
    float top = 90.f, item_h = 54.f;
    int idx = (int)((ty - top) / item_h);
    if (ty >= top && idx >= 0 && idx < TAB_COUNT) {
        a->tab = idx;
        a->overlay = OV_NONE;
        a->settings.last_tab = idx;
    }
}

static void handle_mini_touch(App *a) {
    if (!a->in.touch_pressed) return;
    if (a->in.touch_y < VW_SCREEN_H - VW_MINI_BAR_H) return;
    float play_x = VW_SCREEN_W - 78.f;
    float next_x = VW_SCREEN_W - 34.f;
    float prev_x = VW_SCREEN_W - 122.f;
    float cy = VW_SCREEN_H - VW_MINI_BAR_H * 0.5f;
    if (fabsf(a->in.touch_x - play_x) < 26.f && fabsf(a->in.touch_y - cy) < 26.f) {
        player_toggle_pause(a->player);
    } else if (fabsf(a->in.touch_x - next_x) < 26.f && fabsf(a->in.touch_y - cy) < 26.f) {
        player_next(a->player);
    } else if (fabsf(a->in.touch_x - prev_x) < 26.f && fabsf(a->in.touch_y - cy) < 26.f) {
        player_prev(a->player);
    } else if (player_current_item(a->player)) {
        a->overlay = OV_NOW_PLAYING;
        a->np_focus = 0;
    }
}

void app_update(App *a) {
    if (!a) return;
    static uint64_t last_ms;
    uint64_t now = util_now_ms();
    float dt = last_ms ? (float)(now - last_ms) / 1000.f : 0.016f;
    last_ms = now;
    if (dt < 0.f) dt = 0.f;
    if (dt > 0.1f) dt = 0.1f;
    a->dt = dt;
    a->time += dt;
    a->eq_phase += dt;

    static float net_timer;
    net_timer += dt;
    if (net_timer > 2.f) {
        net_timer = 0.f;
        platform_network_poll();
    }

    if (a->toast_t > 0.f) a->toast_t -= dt;

    // The system keyboard is modal and owns the pad while it is up. Poll it
    // here so audio and artwork keep running behind the dialog.
    bool ime_up = ime_active();
    if (ime_up) {
        char text[APP_MAX_INPUT];
        int r = ime_poll(text, sizeof text);
        if (r > 0) {
            util_copy(a->input_buf, sizeof a->input_buf, text);
            app_submit_input(a);
        } else if (r < 0) {
            app_toast(a, "Cancelled");
        }
        ime_up = (r == 0);
    }
    if (!ime_up) {
        input_update(&a->in, dt);
        stick_to_dpad(a);
    }

    if (a->player) player_update(a->player);
    artwork_tick();

    // Async completions
    if (a->scan_task) {
        if (task_poll_and_release(&a->scan_task)) { /* deliver already applied */ }
    }
    if (a->on_task) {
        if (task_poll_and_release(&a->on_task)) { }
    }
    if (a->search_task) {
        if (task_poll_and_release(&a->search_task)) { }
    }

    app_note_playing(a);

    // Nothing below may act on the pad while the dialog has it.
    if (ime_up) return;

    if (a->overlay == OV_NONE) {
        handle_sidebar_touch(a);
        handle_mini_touch(a);
        // Chrome handled this tap; do not let the screen act on it as well.
        if (a->in.touch_pressed &&
            (a->in.touch_x <= VW_SIDEBAR_W || a->in.touch_y >= VW_SCREEN_H - VW_MINI_BAR_H))
            a->in.touch_pressed = false;
    }

    if (a->overlay != OV_NONE) {
        dispatch_overlay(a);
    } else {
        // Analog stick left/right jumps between tabs; the D-pad belongs to
        // the screens (chips, sliders, seeking).
        static float tab_cd;
        if (tab_cd > 0.f) tab_cd -= dt;
        float ax = a->in.nav_x < 0.f ? -a->in.nav_x : a->in.nav_x;
        if (ax > 0.85f && tab_cd <= 0.f) {
            a->tab = (a->tab + (a->in.nav_x > 0.f ? 1 : TAB_COUNT - 1)) % TAB_COUNT;
            a->settings.last_tab = a->tab;
            tab_cd = 0.35f;
            s_have_note = false;
        }
        dispatch_screen(a);
    }

    // Global shortcuts that screens did not consume.
    if (a->overlay == OV_NONE) {
        if (a->in.pressed[VW_BTN_TRIANGLE]) {
            a->overlay = OV_NOW_PLAYING;
            a->np_focus = 0;
            consume(a, VW_BTN_TRIANGLE);
        }
        if (a->in.pressed[VW_BTN_START]) {
            a->overlay = OV_MENU;
            a->menu_focus = 0;
            consume(a, VW_BTN_START);
        }
        if (a->in.pressed[VW_BTN_L] && player_queue_count(a->player) > 0) {
            player_prev(a->player);
            consume(a, VW_BTN_L);
        }
        if (a->in.pressed[VW_BTN_R] && player_queue_count(a->player) > 0) {
            player_next(a->player);
            consume(a, VW_BTN_R);
        }
        if (a->in.pressed[VW_BTN_BACK]) {
            if (a->tab != TAB_HOME) {
                a->tab = TAB_HOME;
                a->settings.last_tab = a->tab;
                a->overlay = OV_NONE;
            } else {
                a->overlay = OV_QUIT;
                a->quit_focus = 1;
            }
            consume(a, VW_BTN_BACK);
        }
    }

    // Periodic persistence
    static float save_timer;
    save_timer += dt;
    if (save_timer > 4.f) {
        save_timer = 0.f;
        if (a->store) store_flush(a->store);
        if (a->settings.last_tab != a->tab) {
            a->settings.last_tab = a->tab;
            settings_save(&a->settings);
        }
    }
}

// ---------------------------------------------------------------------------
// Chrome: sidebar + mini player
// ---------------------------------------------------------------------------
static const VwIcon kTabIcons[TAB_COUNT] = {
    ICON_HOME, ICON_RADIO, ICON_LIBRARY, ICON_SEARCH, ICON_PLAYLIST, ICON_HEART, ICON_SETTINGS,
};

void app_draw_sidebar(App *a) {
    vw_rect(0, 0, VW_SIDEBAR_W, VW_SCREEN_H, VW_C_PANEL);
    vw_rect(VW_SIDEBAR_W - 1.f, 0, 1.f, VW_SCREEN_H, VW_RGBA(255, 255, 255, 12));

    // Logo: three waveform bars.
    for (int i = 0; i < 3; ++i) {
        float hgt = 10.f + (float)((i * 7) % 12);
        vw_round_rect(30.f + (float)i * 12.f, 44.f - hgt * 0.5f, 6.f, hgt, 3.f,
                      i == 1 ? VW_C_ACCENT : VW_RGBA(64, 140, 255, 150));
    }

    // Seven tabs must fit between the logo and the status cluster.
    float top = 90.f, item_h = 54.f;
    for (int i = 0; i < TAB_COUNT; ++i) {
        float y = top + (float)i * item_h;
        bool active = a->tab == i;
        if (active) {
            vw_round_rect(16.f, y + 4.f, 60.f, 46.f, 14.f, VW_C_ACCENT_BG);
            vw_round_rect(16.f, y + 12.f, 3.f, 30.f, 1.5f, VW_C_ACCENT);
        }
        vw_icon(kTabIcons[i], 46.f, y + 27.f, 23.f, active ? VW_C_TEXT : VW_C_TEXT_FAINT);
    }

    // Status cluster
    int batt = platform_battery_percent();
    bool charging = platform_charging();
    int by = 512;
    vw_icon(platform_network_connected() ? ICON_WIFI : ICON_CLOSE, 28.f, (float)by + 6.f, 18.f,
            platform_network_connected() ? VW_C_SUCCESS : VW_C_TEXT_FAINT);
    char btxt[16];
    if (batt >= 0) snprintf(btxt, sizeof btxt, "%d%%", batt);
    else util_copy(btxt, sizeof btxt, "--");
    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, 46, by - 2, charging ? VW_C_SUCCESS : VW_C_TEXT_DIM,
              btxt);
}

void app_draw_mini_player(App *a) {
    float x = VW_SIDEBAR_W;
    float y = VW_SCREEN_H - VW_MINI_BAR_H;
    float w = VW_SCREEN_W - VW_SIDEBAR_W;

    vw_rect_gradient(x, y, w, VW_MINI_BAR_H, VW_RGB(11, 14, 20), VW_RGB(5, 7, 10));
    vw_rect(x, y, w, 1.f, VW_RGBA(255, 255, 255, 16));

    const VwPlayerItem *it = player_current_item(a->player);
    if (!it || !it->url) {
        vw_round_rect(x + 18.f, y + 14.f, 42.f, 42.f, 9.f, VW_C_PANEL2);
        vw_icon(ICON_MUSIC, x + 39.f, y + 35.f, 21.f, VW_C_TEXT_FAINT);
        draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)x + 74, (int)y + 14, VW_C_TEXT_DIM,
                  "Nothing playing");
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)x + 74, (int)y + 38, VW_C_TEXT_FAINT,
                  "Pick a track from your library or the radio");
        return;
    }

    int64_t dur = player_duration_ms(a->player);
    int64_t pos = player_position_ms(a->player);
    bool live = player_is_live(a->player);
    float frac = (!live && dur > 0) ? (float)((double)pos / (double)dur) : 0.f;
    if (frac < 0.f) frac = 0.f;
    if (frac > 1.f) frac = 1.f;
    vw_rect(x, y, w * frac, 2.f, VW_C_ACCENT);

    const char *art_key = it->art_url ? it->art_url : it->url;
    VwArt *art = artwork_request(art_key, art_key);
    float art_size = 44.f;
    vw_round_rect(x + 17.f, y + 13.f, art_size, art_size, 9.f, VW_C_PANEL2);
    if (artwork_ready(art)) artwork_draw(art, x + 17.f, y + 13.f, art_size, art_size);
    else vw_icon(ICON_MUSIC, x + 17.f + art_size * 0.5f, y + 13.f + art_size * 0.5f, 18.f,
                 VW_C_TEXT_FAINT);

    float tx = x + 74.f;
    float tw = VW_SCREEN_W - tx - 170.f;
    const char *stream_title = player_stream_title(a->player);
    const char *title = (stream_title && stream_title[0]) ? stream_title
                                                          : (it->title ? it->title : "");
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)tx, (int)y + 11, (int)tw, VW_C_TEXT,
                      title);

    VwPlayerState st = player_state(a->player);
    char sub[256];
    if (st == VW_PLAYER_LOADING) {
        util_copy(sub, sizeof sub, live ? "Connecting to stream..." : "Buffering...");
    } else if (st == VW_PLAYER_ERROR) {
        util_copy(sub, sizeof sub, player_error(a->player));
    } else {
        const char *artist = it->artist ? it->artist : "";
        const char *album = it->album ? it->album : "";
        if (artist[0] && album[0]) snprintf(sub, sizeof sub, "%s  -  %s", artist, album);
        else util_copy(sub, sizeof sub, artist[0] ? artist : (album[0] ? album : it->subtitle
                                                                                 ? it->subtitle
                                                                                 : ""));
    }
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)y + 36, (int)tw,
                      st == VW_PLAYER_ERROR ? VW_C_DANGER : VW_C_TEXT_DIM, sub);

    float cy = y + VW_MINI_BAR_H * 0.5f;
    float play_x = VW_SCREEN_W - 78.f;
    vw_icon(ICON_PREV, VW_SCREEN_W - 122.f, cy, 22.f, VW_C_TEXT_DIM);
    vw_icon(st == VW_PLAYER_PLAYING ? ICON_PAUSE : ICON_PLAY, play_x, cy, 26.f, VW_C_TEXT);
    vw_icon(ICON_NEXT, VW_SCREEN_W - 34.f, cy, 22.f, VW_C_TEXT_DIM);

    if (live) {
        vw_tag(VW_SCREEN_W - 190.f, cy - 10.f, "LIVE", VW_C_DANGER);
    } else if (st == VW_PLAYER_PLAYING) {
        vw_equalizer(VW_SCREEN_W - 196.f, cy - 10.f, 26.f, 20.f, a->eq_phase, VW_C_ACCENT);
    }
}

void app_draw_chrome(App *a) {
    app_draw_sidebar(a);
    app_draw_mini_player(a);
}

void app_draw(App *a) {
    if (!a) return;
    vw_rect_gradient(0, 0, VW_SCREEN_W, VW_SCREEN_H, VW_RGB(5, 8, 14), VW_C_BG);

    app_draw_sidebar(a);

    switch (a->tab) {
    case TAB_HOME: screen_home_draw(a); break;
    case TAB_ONLINE: screen_online_draw(a); break;
    case TAB_LIBRARY: screen_library_draw(a); break;
    case TAB_SEARCH: screen_search_draw(a); break;
    case TAB_PLAYLISTS: screen_playlists_draw(a); break;
    case TAB_FAVORITES: screen_favorites_draw(a); break;
    case TAB_SETTINGS: screen_settings_draw(a); break;
    default: break;
    }

    app_draw_mini_player(a);

    if (a->toast_t > 0.f) {
        float alpha = a->toast_t > 0.6f ? 1.f : a->toast_t / 0.6f;
        vw_toast(a->toast, alpha);
    }

    switch (a->overlay) {
    case OV_NOW_PLAYING: overlay_now_playing_draw(a); break;
    case OV_MENU: overlay_menu_draw(a); break;
    case OV_QUEUE: overlay_queue_draw(a); break;
    case OV_QUIT: overlay_quit_draw(a); break;
    case OV_PLAYLIST_PICKER: overlay_picker_draw(a); break;
    default: break;
    }
}

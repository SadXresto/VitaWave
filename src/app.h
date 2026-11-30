// VitaWave - application shell: tabs, overlays, background jobs, playback glue
#ifndef VW_APP_H
#define VW_APP_H

#include <stdbool.h>
#include <stdint.h>

#include "audio/player.h"
#include "input/input.h"
#include "library/library.h"
#include "library/store.h"
#include "net/online.h"
#include "net/task.h"
#include "settings/settings.h"

typedef enum {
    TAB_HOME = 0,
    TAB_ONLINE,
    TAB_LIBRARY,
    TAB_SEARCH,
    TAB_PLAYLISTS,
    TAB_FAVORITES,
    TAB_SETTINGS,
    TAB_COUNT
} AppTab;

typedef enum {
    OV_NONE = 0,
    OV_NOW_PLAYING,
    OV_MENU,
    OV_QUEUE,
    OV_INPUT,
    OV_QUIT,
    OV_PLAYLIST_PICKER
} Overlay;

typedef enum {
    INPUT_SEARCH = 0,
    INPUT_JAMENDO,
    INPUT_STREAM_URL,
    INPUT_ONLINE_QUERY
} InputTarget;

typedef enum {
    ON_SECTION_RADIO = 0,
    ON_SECTION_AUDIUS,
    ON_SECTION_ARCHIVE,
    ON_SECTION_JAMENDO,
    ON_SECTION_COUNT
} OnlineSection;

#define APP_MAX_INPUT 96

typedef struct App {
    VwSettings settings;
    VwStore   *store;
    VwLibrary *library;
    VwPlayer  *player;
    VwInput    in;

    bool  running;
    int   tab;
    int   overlay;
    float time;
    float dt;

    char  toast[160];
    float toast_t;

    int focus[TAB_COUNT];
    int scroll[TAB_COUNT];

    // --- library screen ---
    int       lib_view;      // 0 songs, 1 albums, 2 artists
    int       lib_detail;    // -1 list, else album/artist index
    int      *lib_items;     // indices into the library for the current view
    int       lib_item_count;
    uint32_t  lib_revision;

    VwTask   *scan_task;
    volatile int  scan_found;
    volatile bool scan_running;
    char      scan_label[128];

    // --- playlists ---
    int pl_open;         // -1 = list of playlists
    int pl_item_focus;
    int pl_item_scroll;
    int picker_playlist; // for OV_PLAYLIST_PICKER

    // --- settings ---
    int set_focus;
    int set_scroll;

    // --- online screen ---
    int           on_section;
    int           on_radio_view;   // 0 genres, 1 station list
    int           on_genre;
    int           on_album_view;
    char          on_title[128];
    VwOnlineList *on_list;
    VwTask       *on_task;
    bool          on_loading;
    int           on_loading_section;
    int           on_focus;
    int           on_scroll;
    char          on_query[96];

    // --- search ---
    char          search_query[APP_MAX_INPUT];
    VwOnlineList *search_list;
    VwTask       *search_task;
    bool          search_loading;
    bool          search_loaded;
    int          *search_local;
    int           search_local_count;
    int           search_focus;
    int           search_scroll;

    // --- text input (system keyboard) ---
    int  input_target;
    char input_buf[APP_MAX_INPUT];

    // --- overlays ---
    int   np_focus;
    int   menu_focus;
    int   queue_focus;
    int   queue_scroll;
    int   quit_focus;
    float eq_phase;
} App;

// --- lifecycle ------------------------------------------------------------
App *app_create(void);
void app_destroy(App *app);
// Persists resume point, settings and playlists, then stops audio. Call this
// before exiting the process.
void app_shutdown_save(App *app);
void app_update(App *app);
void app_draw(App *app);
bool app_is_running(const App *app);
void app_request_quit(App *app);

// --- shared helpers used by screens ---------------------------------------
void app_toast(App *app, const char *fmt, ...);
void app_save_settings(App *app);

// Playback from the local library: `indices` are library indices.
void app_play_library(App *app, const int *indices, int count, int start, const char *queue_name);
void app_play_entry(App *app, const VwEntry *entry, const VwEntry *queue, int count, int start,
                    const char *queue_name);
void app_play_online(App *app, const VwOnlineList *list, int start);
void app_play_track_now(App *app, const VwTrack *track, int start_in_library);

// Converts a library track to a persistent entry.
void app_entry_from_track(const VwTrack *t, VwEntry *out);
// Persists the currently playing item to recently played + resume point.
void app_note_playing(App *app);

// Async jobs
void app_start_scan(App *app);
void app_online_load(App *app, int section, const char *query);
void app_online_load_genre(App *app, int genre);
void app_online_load_album(App *app, const char *identifier);
void app_search_run(App *app);
void app_open_input(App *app, int target, const char *initial);
void app_submit_input(App *app);

// Playlist helpers
void app_add_current_to_playlist(App *app, int playlist_index);
void app_add_entry_to_playlist(App *app, const VwEntry *entry);
VwEntry app_current_entry(App *app, bool *valid);

// Draws the persistent sidebar and the mini player; returns nothing.
void app_draw_chrome(App *app);
void app_draw_sidebar(App *app);
void app_draw_mini_player(App *app);

// --- screens -------------------------------------------------------------
void screen_home_input(App *app);
void screen_home_draw(App *app);
void screen_online_input(App *app);
void screen_online_draw(App *app);
void screen_library_input(App *app);
void screen_library_draw(App *app);
void screen_search_input(App *app);
void screen_search_draw(App *app);
void screen_playlists_input(App *app);
void screen_playlists_draw(App *app);
void screen_favorites_input(App *app);
void screen_favorites_draw(App *app);
void screen_settings_input(App *app);
void screen_settings_draw(App *app);

// --- overlays ------------------------------------------------------------
void overlay_now_playing_input(App *app);
void overlay_now_playing_draw(App *app);
void overlay_menu_input(App *app);
void overlay_menu_draw(App *app);
void overlay_queue_input(App *app);
void overlay_queue_draw(App *app);
void overlay_quit_input(App *app);
void overlay_quit_draw(App *app);
void overlay_picker_input(App *app);
void overlay_picker_draw(App *app);

#endif

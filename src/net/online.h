// VitaWave - legal online music sources: internet radio, Audius, Archive.org,
// and optional Jamendo. All calls block: run them from a VwTask worker.
#ifndef VW_ONLINE_H
#define VW_ONLINE_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    VW_SRC_RADIO = 0,
    VW_SRC_AUDIUS,
    VW_SRC_ARCHIVE,
    VW_SRC_JAMENDO
} VwOnlineSource;

typedef struct {
    char id[80];
    char title[192];
    char artist[128];
    char subtitle[192];
    char stream_url[640];
    char art_url[384];
    int  duration_ms;   // 0 for live radio
    int  bitrate;
    int  source;        // VwOnlineSource
} VwOnlineItem;

typedef struct {
    VwOnlineItem *items;
    int           count;
    int           cap;
    bool          ok;
    char          error[192];
    char          title[96];   // section label, e.g. "Trending on Audius"
} VwOnlineList;

VwOnlineList *online_list_create(void);
void online_list_free(VwOnlineList *list);
void online_list_clear(VwOnlineList *list);
bool online_list_add(VwOnlineList *list, const VwOnlineItem *item);
void online_list_fail(VwOnlineList *list, const char *message);

// --- Internet radio (Radio Browser, no API key required) -----------------
bool radio_top(VwOnlineList *out, int limit);
bool radio_search(VwOnlineList *out, const char *query, int limit);
bool radio_by_tag(VwOnlineList *out, const char *tag, int limit);
// Genres offered in the UI. Index into radio_genre_count().
int         radio_genre_count(void);
const char *radio_genre_name(int index);
bool        radio_by_genre(VwOnlineList *out, int genre_index, int limit);

// --- Audius (public API, no key) ----------------------------------------
bool audius_trending(VwOnlineList *out, int limit);
bool audius_search(VwOnlineList *out, const char *query, int limit);

// --- Archive.org --------------------------------------------------------
// Search returns album/collection entries; use archive_tracks() to expand one.
bool archive_search(VwOnlineList *out, const char *query, int limit);
bool archive_tracks(VwOnlineList *out, const char *identifier);

// --- Jamendo (requires a free client_id, user supplied) -----------------
bool jamendo_search(VwOnlineList *out, const char *query, int limit, const char *client_id);

// Direct stream URL entry: validates the URL shape only (no network probe).
bool online_direct_stream(VwOnlineList *out, const char *url, const char *label);

#endif

// VitaWave - playback engine: queue, transport controls, shuffle/repeat,
// local decoding and internet radio streams. UI-thread safe.
#ifndef VW_PLAYER_H
#define VW_PLAYER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    VW_PLAYER_STOPPED = 0,
    VW_PLAYER_LOADING,
    VW_PLAYER_PLAYING,
    VW_PLAYER_PAUSED,
    VW_PLAYER_ERROR
} VwPlayerState;

typedef enum { VW_REPEAT_OFF = 0, VW_REPEAT_ALL, VW_REPEAT_ONE } VwRepeatMode;

typedef enum { VW_ITEM_LOCAL = 0, VW_ITEM_STREAM } VwItemKind;

typedef struct {
    char    *url;        // ux0:/music/... or https://...
    char    *title;
    char    *artist;
    char    *album;
    char    *art_url;    // remote artwork (online sources), may be NULL
    char    *subtitle;   // station tags / source name
    int      duration_ms;
    int      kind;       // VwItemKind
    uint32_t art_id;     // optional local artwork id
} VwPlayerItem;

typedef struct VwPlayer VwPlayer;

VwPlayer *player_create(void);
void      player_destroy(VwPlayer *p);

// --- queue -------------------------------------------------------------
void player_set_queue(VwPlayer *p, const VwPlayerItem *items, int count, int start_index,
                      const char *queue_name);
void player_clear_queue(VwPlayer *p);
int  player_queue_count(const VwPlayer *p);
const VwPlayerItem *player_item_at(const VwPlayer *p, int index);
const char *player_queue_name(const VwPlayer *p);
// Replaces a single item's metadata without disturbing playback.
void player_update_item_meta(VwPlayer *p, int index, const char *title, const char *artist,
                             const char *album, const char *art_url);

// --- transport ---------------------------------------------------------
void player_play(VwPlayer *p);
void player_pause(VwPlayer *p);
void player_toggle_pause(VwPlayer *p);
void player_stop(VwPlayer *p);
void player_next(VwPlayer *p);
void player_prev(VwPlayer *p);
bool player_seek_ms(VwPlayer *p, int64_t ms);
void player_set_queue_index(VwPlayer *p, int index);   // jump to a queue entry
void player_replay_current(VwPlayer *p);

void  player_set_volume(VwPlayer *p, float volume);
float player_get_volume(const VwPlayer *p);
void  player_set_repeat(VwPlayer *p, VwRepeatMode mode);
VwRepeatMode player_get_repeat(const VwPlayer *p);
void player_set_shuffle(VwPlayer *p, bool enabled);
bool player_get_shuffle(const VwPlayer *p);

// --- state -------------------------------------------------------------
void player_update(VwPlayer *p);   // call once per frame from the UI thread

VwPlayerState player_state(const VwPlayer *p);
int64_t player_position_ms(const VwPlayer *p);
int64_t player_duration_ms(const VwPlayer *p);
int     player_current_index(const VwPlayer *p);
const VwPlayerItem *player_current_item(const VwPlayer *p);
bool    player_is_live(const VwPlayer *p);
bool    player_has_previous(const VwPlayer *p);

const char *player_error(const VwPlayer *p);
const char *player_stream_title(const VwPlayer *p);
uint32_t    player_generation(const VwPlayer *p);
int         player_buffered_percent(const VwPlayer *p);
uint32_t    player_underruns(const VwPlayer *p);

#endif

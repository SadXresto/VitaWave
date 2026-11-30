#include "audio/player.h"

#include "audio/audio_out.h"
#include "audio/decode.h"
#include "core/log.h"
#include "core/ringbuf.h"
#include "core/str.h"
#include "core/thread.h"
#include "core/util.h"
#include "net/http.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PCM_RING_BYTES (48000u * 4u * 4u)   // ~4 s of stereo audio
#define DECODE_CHUNK_FRAMES 4096

struct VwPlayer {
    pthread_mutex_t lock;
    // Guards the HttpStream pointer and lifetime. The decode worker blocks in
    // http_stream_read() while the UI thread polls title/error state, and the
    // worker frees the stream the moment a track ends: without this the UI can
    // read a freed stream, which is the online-playback crash (C2-12828-1).
    pthread_mutex_t stream_lock;
    RingBuf         pcm;
    Thread          worker;
    volatile bool   running;

    VwPlayerItem   *items;
    int             count;
    int             cap;
    int            *order;
    int             order_count;
    int             order_pos;
    char            queue_name[64];

    VwPlayerState   state;
    volatile uint32_t generation;
    uint32_t        worker_generation;
    bool            worker_busy;
    bool            awaiting_advance;

    int64_t         worker_base_ms;
    int64_t         worker_frames;
    int64_t         duration_ms;
    int64_t         seek_request;
    bool            seek_pending;
    bool            live;
    char            error[160];
    char            stream_title[160];

    float           volume;
    VwRepeatMode    repeat;
    bool            shuffle;

    HttpStream     *stream;
    volatile bool   stream_cancel;
};

// ---------------------------------------------------------------------------
// Items and queue order
// ---------------------------------------------------------------------------
static void item_free(VwPlayerItem *it) {
    free(it->url);
    free(it->title);
    free(it->artist);
    free(it->album);
    free(it->art_url);
    free(it->subtitle);
    memset(it, 0, sizeof *it);
}

static char *dup_or_empty(const char *s) { return str_dup(s ? s : ""); }

static bool item_copy(VwPlayerItem *dst, const VwPlayerItem *src) {
    memset(dst, 0, sizeof *dst);
    dst->url = dup_or_empty(src->url);
    dst->title = dup_or_empty(src->title);
    dst->artist = dup_or_empty(src->artist);
    dst->album = dup_or_empty(src->album);
    dst->art_url = dup_or_empty(src->art_url);
    dst->subtitle = dup_or_empty(src->subtitle);
    dst->duration_ms = src->duration_ms;
    dst->kind = src->kind;
    dst->art_id = src->art_id;
    return dst->url && dst->title && dst->artist && dst->album && dst->art_url &&
           dst->subtitle;
}

static int current_index_locked(const VwPlayer *p) {
    if (p->count == 0 || p->order_count == 0) return -1;
    if (p->order_pos < 0 || p->order_pos >= p->order_count) return -1;
    return p->order[p->order_pos];
}

// Rebuilds the play order, optionally keeping `keep` as the current entry.
static void rebuild_order_locked(VwPlayer *p, int keep) {
    free(p->order);
    p->order = NULL;
    p->order_count = 0;
    p->order_pos = 0;
    if (p->count <= 0) return;
    p->order = (int *)malloc(sizeof(int) * (size_t)p->count);
    if (!p->order) return;
    p->order_count = p->count;
    for (int i = 0; i < p->count; ++i) p->order[i] = i;

    if (p->shuffle && p->count > 1) {
        util_shuffle_ints(p->order, p->count);
        if (keep >= 0 && keep < p->count) {
            for (int i = 0; i < p->count; ++i) {
                if (p->order[i] == keep) {
                    int t = p->order[0];
                    p->order[0] = keep;
                    p->order[i] = t;
                    break;
                }
            }
        }
        p->order_pos = 0;
    } else {
        p->order_pos = util_clampi(keep, 0, p->count - 1);
    }
}

// ---------------------------------------------------------------------------
// Worker
// ---------------------------------------------------------------------------
static bool worker_still_current(VwPlayer *p, uint32_t gen) {
    pthread_mutex_lock(&p->lock);
    bool same = (p->generation == gen) && p->running;
    pthread_mutex_unlock(&p->lock);
    return same;
}

static void worker_fail(VwPlayer *p, uint32_t gen, const char *message) {
    pthread_mutex_lock(&p->lock);
    if (p->generation == gen) {
        util_copy(p->error, sizeof p->error, message ? message : "Playback failed");
        p->state = VW_PLAYER_ERROR;
        p->awaiting_advance = false;
        audio_out_set_active(false);
        LOGE("player: %s", p->error);
    }
    pthread_mutex_unlock(&p->lock);
}

static void stream_cleanup(VwPlayer *p) {
    HttpStream *st;
    // Wait for any in-flight read to leave before the stream memory goes away.
    pthread_mutex_lock(&p->stream_lock);
    st = p->stream;
    p->stream = NULL;
    p->stream_cancel = true;
    pthread_mutex_unlock(&p->stream_lock);
    if (st) {
        http_stream_stop(st);
        http_stream_destroy(st);
    }
    p->stream_cancel = false;
}

static int stream_read_cb(void *ctx, void *buf, int len) {
    VwPlayer *p = (VwPlayer *)ctx;
    for (;;) {
        pthread_mutex_lock(&p->stream_lock);
        HttpStream *st = p->stream;
        if (!st || p->stream_cancel) {
            pthread_mutex_unlock(&p->stream_lock);
            return -1;
        }
        // Held across the call on purpose: it blocks for at most one buffer
        // timeout (~150 ms), and it keeps http_stream_destroy out of the way.
        int got = http_stream_read(st, buf, len);
        pthread_mutex_unlock(&p->stream_lock);
        if (got == -2) continue;  // read timeout, keep waiting for the stream
        return got;
    }
}

static void decode_current(VwPlayer *p, uint32_t gen) {
    pthread_mutex_lock(&p->lock);
    int idx = current_index_locked(p);
    if (idx < 0) {
        p->state = VW_PLAYER_STOPPED;
        pthread_mutex_unlock(&p->lock);
        return;
    }
    char url[512];
    util_copy(url, sizeof url, p->items[idx].url ? p->items[idx].url : "");
    int kind = p->items[idx].kind;
    pthread_mutex_unlock(&p->lock);

    if (!url[0]) {
        worker_fail(p, gen, "This entry has no playable URL");
        return;
    }

    HttpStream *st = NULL;
    if (kind == VW_ITEM_STREAM) {
        st = http_stream_start(url, "VitaWave/1.0 (PS Vita)", true);
        if (!st) {
            worker_fail(p, gen, "Cannot open this stream. Check the connection.");
            return;
        }
        pthread_mutex_lock(&p->stream_lock);
        p->stream = st;
        p->stream_cancel = false;
        pthread_mutex_unlock(&p->stream_lock);
    }

    Decoder *dec = (kind == VW_ITEM_STREAM) ? decoder_open_mp3_stream(stream_read_cb, p)
                                            : decoder_open_file(url);
    if (!dec) {
        if (worker_still_current(p, gen)) {
            if (kind == VW_ITEM_STREAM) {
                const char *err = http_stream_error(st);
                worker_fail(p, gen, (err && *err) ? err : "Unsupported stream codec (MP3 only)");
            } else {
                worker_fail(p, gen, "Cannot decode this file (corrupt or unsupported)");
            }
        }
        stream_cleanup(p);
        return;
    }

    pthread_mutex_lock(&p->lock);
    if (gen != p->generation || !p->running) {
        pthread_mutex_unlock(&p->lock);
        decoder_close(dec);
        stream_cleanup(p);
        return;
    }
    DecoderInfo info;
    decoder_get_info(dec, &info);
    p->duration_ms = info.duration_ms;
    p->live = (kind == VW_ITEM_STREAM) || info.duration_ms < 0;
    p->worker_base_ms = 0;
    p->worker_frames = 0;
    p->seek_pending = false;
    p->awaiting_advance = false;
    p->error[0] = '\0';
    if (kind != VW_ITEM_STREAM) p->stream_title[0] = '\0';
    p->state = VW_PLAYER_PLAYING;
    pthread_mutex_unlock(&p->lock);
    audio_out_set_active(true);
    LOGI("player: playing %s%s", (kind == VW_ITEM_STREAM) ? "stream " : "", url);

    int16_t *pcm = (int16_t *)malloc(sizeof(int16_t) * 2 * DECODE_CHUNK_FRAMES);
    if (!pcm) {
        worker_fail(p, gen, "Out of memory");
        decoder_close(dec);
        stream_cleanup(p);
        return;
    }

    while (p->running) {
        pthread_mutex_lock(&p->lock);
        if (gen != p->generation) {
            pthread_mutex_unlock(&p->lock);
            break;
        }
        bool paused = (p->state == VW_PLAYER_PAUSED);
        bool do_seek = p->seek_pending;
        int64_t seek_to = p->seek_request;
        if (do_seek) p->seek_pending = false;
        pthread_mutex_unlock(&p->lock);

        if (do_seek && !p->live) {
            if (decoder_is_seekable(dec) && decoder_seek_ms(dec, seek_to)) {
                audio_out_flush();
                pthread_mutex_lock(&p->lock);
                p->worker_base_ms = seek_to;
                p->worker_frames = 0;
                pthread_mutex_unlock(&p->lock);
            }
        }
        if (paused) {
            thread_sleep_ms(15);
            continue;
        }

        int n = decoder_read(dec, pcm, DECODE_CHUNK_FRAMES);
        if (n == DEC_AGAIN) {  // decoder is waiting on the network, not broken
            thread_sleep_ms(5);
            continue;
        }
        if (n < 0) {
            if (worker_still_current(p, gen)) {
                const char *err = st ? http_stream_error(st) : NULL;
                if (!err || !*err) err = decoder_error(dec);
                worker_fail(p, gen, (err && *err) ? err : "Playback error");
            }
            break;
        }
        if (n == 0) {
            pthread_mutex_lock(&p->lock);
            if (gen == p->generation) {
                if (p->live) {
                    util_copy(p->error, sizeof p->error,
                              "Stream ended - pick another station");
                    p->state = VW_PLAYER_ERROR;
                    audio_out_set_active(false);
                } else {
                    p->awaiting_advance = true;
                }
            }
            pthread_mutex_unlock(&p->lock);
            break;
        }

        pthread_mutex_lock(&p->lock);
        if (gen == p->generation) p->worker_frames += n;
        pthread_mutex_unlock(&p->lock);

        int total = n * 4;
        int written = 0;
        while (written < total && p->running) {
            if (!worker_still_current(p, gen)) break;
            uint32_t w =
                rb_write(&p->pcm, (const uint8_t *)pcm + written, (uint32_t)(total - written));
            written += (int)w;
            if (w == 0) thread_sleep_ms(8);
        }
    }

    free(pcm);
    decoder_close(dec);
    stream_cleanup(p);
}

static void *player_worker(void *arg) {
    VwPlayer *p = (VwPlayer *)arg;
    while (p->running) {
        pthread_mutex_lock(&p->lock);
        bool can_work = p->running && !p->worker_busy && !p->awaiting_advance &&
                        p->count > 0 &&
                        (p->state == VW_PLAYER_LOADING || p->state == VW_PLAYER_PLAYING);
        uint32_t gen = p->generation;
        if (can_work) {
            p->worker_busy = true;
            p->worker_generation = gen;
        }
        pthread_mutex_unlock(&p->lock);
        if (!can_work) {
            thread_sleep_ms(10);
            continue;
        }
        decode_current(p, gen);
        pthread_mutex_lock(&p->lock);
        p->worker_busy = false;
        pthread_mutex_unlock(&p->lock);
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Transport internals
// ---------------------------------------------------------------------------
static void reset_track_locked(VwPlayer *p) {
    p->duration_ms = 0;
    p->worker_base_ms = 0;
    p->worker_frames = 0;
    p->seek_pending = false;
    p->awaiting_advance = false;
    p->error[0] = '\0';
    p->state = VW_PLAYER_LOADING;
}

static bool step_queue(VwPlayer *p, int direction, bool auto_end) {
    pthread_mutex_lock(&p->lock);
    if (p->count == 0 || p->order_count == 0) {
        pthread_mutex_unlock(&p->lock);
        return false;
    }
    int pos = p->order_pos + direction;
    if (pos >= p->order_count) {
        if (p->repeat == VW_REPEAT_ALL && p->order_count > 0)
            pos = 0;
        else {
            pthread_mutex_unlock(&p->lock);
            return false;
        }
    }
    if (pos < 0) pos = 0;
    if (pos == p->order_pos && direction < 0) {
        pthread_mutex_unlock(&p->lock);
        return false;
    }
    p->order_pos = pos;
    p->generation++;
    reset_track_locked(p);
    if (!auto_end) p->stream_title[0] = '\0';
    pthread_mutex_unlock(&p->lock);
    audio_out_set_active(true);
    audio_out_flush();
    return true;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
VwPlayer *player_create(void) {
    VwPlayer *p = (VwPlayer *)calloc(1, sizeof(VwPlayer));
    if (!p) return NULL;
    pthread_mutex_init(&p->lock, NULL);
    pthread_mutex_init(&p->stream_lock, NULL);
    if (!rb_init(&p->pcm, PCM_RING_BYTES)) {
        pthread_mutex_destroy(&p->stream_lock);
    pthread_mutex_destroy(&p->lock);
        free(p);
        return NULL;
    }
    if (!audio_out_init(&p->pcm)) {
        rb_free(&p->pcm);
        pthread_mutex_destroy(&p->stream_lock);
    pthread_mutex_destroy(&p->lock);
        free(p);
        return NULL;
    }
    p->running = true;
    p->state = VW_PLAYER_STOPPED;
    p->volume = 0.85f;
    p->repeat = VW_REPEAT_OFF;
    p->shuffle = false;
    audio_out_set_volume(p->volume);
    audio_out_set_active(false);
    if (!thread_start(&p->worker, player_worker, p, "vw-player")) {
        p->running = false;
        audio_out_shutdown();
        rb_free(&p->pcm);
        pthread_mutex_destroy(&p->stream_lock);
    pthread_mutex_destroy(&p->lock);
        free(p);
        return NULL;
    }
    LOGI("player ready");
    return p;
}

void player_destroy(VwPlayer *p) {
    if (!p) return;
    p->running = false;
    pthread_mutex_lock(&p->lock);
    p->generation++;
    p->state = VW_PLAYER_STOPPED;
    p->stream_cancel = true;
    pthread_mutex_unlock(&p->lock);
    // Let the decoder leave http_stream_read() before the stream is freed.
    if (p->worker.running) thread_join(&p->worker);
    stream_cleanup(p);
    audio_out_shutdown();
    for (int i = 0; i < p->count; ++i) item_free(&p->items[i]);
    free(p->items);
    free(p->order);
    rb_free(&p->pcm);
    pthread_mutex_destroy(&p->stream_lock);
    pthread_mutex_destroy(&p->lock);
    free(p);
}

void player_set_queue(VwPlayer *p, const VwPlayerItem *items, int count, int start_index,
                      const char *queue_name) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    for (int i = 0; i < p->count; ++i) item_free(&p->items[i]);
    free(p->items);
    p->items = NULL;
    p->count = 0;
    p->cap = 0;

    if (count > 0 && items) {
        p->items = (VwPlayerItem *)calloc((size_t)count, sizeof(VwPlayerItem));
        if (p->items) {
            p->cap = count;
            for (int i = 0; i < count; ++i) {
                if (item_copy(&p->items[p->count], &items[i]))
                    p->count++;
                else
                    item_free(&p->items[p->count]);
            }
        }
    }
    util_copy(p->queue_name, sizeof p->queue_name, queue_name ? queue_name : "Queue");
    int keep = util_clampi(start_index, 0, p->count > 0 ? p->count - 1 : 0);
    rebuild_order_locked(p, keep);
    p->generation++;
    reset_track_locked(p);
    p->live = false;
    p->stream_title[0] = '\0';
    if (p->count == 0) p->state = VW_PLAYER_STOPPED;
    pthread_mutex_unlock(&p->lock);
    audio_out_flush();
    audio_out_set_active(p->count > 0);
}

void player_clear_queue(VwPlayer *p) { player_stop(p); }

int player_queue_count(const VwPlayer *p) { return p ? p->count : 0; }

const VwPlayerItem *player_item_at(const VwPlayer *p, int index) {
    if (!p || index < 0 || index >= p->count) return NULL;
    return &p->items[index];
}

const char *player_queue_name(const VwPlayer *p) { return p ? p->queue_name : ""; }

void player_update_item_meta(VwPlayer *p, int index, const char *title, const char *artist,
                             const char *album, const char *art_url) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    if (index >= 0 && index < p->count) {
        VwPlayerItem *it = &p->items[index];
        if (title && *title) {
            free(it->title);
            it->title = str_dup(title);
        }
        if (artist && *artist) {
            free(it->artist);
            it->artist = str_dup(artist);
        }
        if (album && *album) {
            free(it->album);
            it->album = str_dup(album);
        }
        if (art_url && *art_url) {
            free(it->art_url);
            it->art_url = str_dup(art_url);
        }
    }
    pthread_mutex_unlock(&p->lock);
}

void player_play(VwPlayer *p) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    if (p->count == 0) {
        pthread_mutex_unlock(&p->lock);
        return;
    }
    if (p->state == VW_PLAYER_PAUSED) {
        p->state = VW_PLAYER_PLAYING;
        audio_out_set_active(true);
    } else if (p->state != VW_PLAYER_PLAYING && p->state != VW_PLAYER_LOADING) {
        p->generation++;
        reset_track_locked(p);
        audio_out_set_active(true);
        audio_out_flush();
    }
    pthread_mutex_unlock(&p->lock);
}

void player_pause(VwPlayer *p) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    if (p->state == VW_PLAYER_PLAYING || p->state == VW_PLAYER_LOADING) {
        p->state = VW_PLAYER_PAUSED;
        audio_out_set_active(false);
    }
    pthread_mutex_unlock(&p->lock);
}

void player_toggle_pause(VwPlayer *p) {
    if (!p) return;
    VwPlayerState st = player_state(p);
    if (st == VW_PLAYER_PLAYING || st == VW_PLAYER_LOADING)
        player_pause(p);
    else
        player_play(p);
}

void player_stop(VwPlayer *p) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    p->generation++;
    p->state = VW_PLAYER_STOPPED;
    p->awaiting_advance = false;
    p->worker_base_ms = 0;
    p->worker_frames = 0;
    p->duration_ms = 0;
    pthread_mutex_unlock(&p->lock);
    audio_out_set_active(false);
    audio_out_flush();
}

void player_next(VwPlayer *p) {
    if (!p) return;
    if (!step_queue(p, +1, false)) player_stop(p);
}

void player_prev(VwPlayer *p) {
    if (!p) return;
    if (player_position_ms(p) > 3000) {
        player_seek_ms(p, 0);
        return;
    }
    if (!step_queue(p, -1, false)) player_seek_ms(p, 0);
}

bool player_seek_ms(VwPlayer *p, int64_t ms) {
    if (!p) return false;
    pthread_mutex_lock(&p->lock);
    if (p->count == 0 || p->state == VW_PLAYER_STOPPED || p->live) {
        pthread_mutex_unlock(&p->lock);
        return false;
    }
    if (ms < 0) ms = 0;
    if (p->duration_ms > 500 && ms > p->duration_ms - 500) ms = p->duration_ms - 500;
    p->seek_request = ms;
    p->seek_pending = true;
    pthread_mutex_unlock(&p->lock);
    return true;
}

void player_set_queue_index(VwPlayer *p, int index) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    if (index < 0 || index >= p->order_count) {
        pthread_mutex_unlock(&p->lock);
        return;
    }
    int pos = index;
    for (int i = 0; i < p->order_count; ++i) {
        if (p->order[i] == index) {
            pos = i;
            break;
        }
    }
    p->order_pos = pos;
    p->generation++;
    reset_track_locked(p);
    pthread_mutex_unlock(&p->lock);
    audio_out_set_active(true);
    audio_out_flush();
}

void player_replay_current(VwPlayer *p) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    p->generation++;
    reset_track_locked(p);
    pthread_mutex_unlock(&p->lock);
    audio_out_set_active(true);
    audio_out_flush();
}

void player_set_volume(VwPlayer *p, float volume) {
    if (!p) return;
    p->volume = util_clampf(volume, 0.f, 1.f);
    audio_out_set_volume(p->volume);
}

float player_get_volume(const VwPlayer *p) { return p ? p->volume : 0.f; }

void player_set_repeat(VwPlayer *p, VwRepeatMode mode) {
    if (!p) return;
    p->repeat = mode;
}

VwRepeatMode player_get_repeat(const VwPlayer *p) { return p ? p->repeat : VW_REPEAT_OFF; }

void player_set_shuffle(VwPlayer *p, bool enabled) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    if (p->shuffle != enabled) {
        int keep = current_index_locked(p);
        p->shuffle = enabled;
        rebuild_order_locked(p, keep);
    }
    pthread_mutex_unlock(&p->lock);
}

bool player_get_shuffle(const VwPlayer *p) { return p ? p->shuffle : false; }

void player_update(VwPlayer *p) {
    if (!p) return;
    bool advance = false;
    pthread_mutex_lock(&p->lock);
    if (p->live && p->stream) {
        char title[128];
        char failure[96];
        bool failed = false;
        title[0] = '\0';
        failure[0] = '\0';
        // Snapshot under the guard: the worker frees the stream as soon as this
        // frame stops looking at it.
        pthread_mutex_lock(&p->stream_lock);
        if (p->stream) {
            http_stream_copy_title(p->stream, title, (int)sizeof title);
            failed = http_stream_failed(p->stream);
            if (failed) {
                http_stream_copy_error(p->stream, failure, (int)sizeof failure);
                if (!failure[0]) util_copy(failure, sizeof failure, "Stream disconnected");
            }
        }
        pthread_mutex_unlock(&p->stream_lock);
        if (title[0]) util_copy(p->stream_title, sizeof p->stream_title, title);
        if (failed && p->state == VW_PLAYER_PLAYING) {
            util_copy(p->error, sizeof p->error, failure);
            p->state = VW_PLAYER_ERROR;
            audio_out_set_active(false);
        }
    }
    if (p->awaiting_advance) {
        p->awaiting_advance = false;
        advance = true;
    }
    VwRepeatMode rep = p->repeat;
    int remaining = p->order_count - 1 - p->order_pos;
    pthread_mutex_unlock(&p->lock);

    if (!advance) return;
    if (rep == VW_REPEAT_ONE) {
        player_replay_current(p);
    } else if (remaining > 0 || rep == VW_REPEAT_ALL) {
        if (!step_queue(p, +1, true)) player_stop(p);
    } else {
        player_stop(p);
    }
}

VwPlayerState player_state(const VwPlayer *p) { return p ? p->state : VW_PLAYER_STOPPED; }

int64_t player_position_ms(const VwPlayer *p) {
    if (!p) return 0;
    VwPlayer *mp = (VwPlayer *)p;
    pthread_mutex_lock(&mp->lock);
    int64_t pos = p->worker_base_ms + p->worker_frames * 1000 / VW_AUDIO_RATE;
    int64_t buffered =
        (int64_t)rb_available(&mp->pcm) / VW_AUDIO_FRAME_BYTES * 1000 / VW_AUDIO_RATE;
    pos -= buffered;
    if (pos < p->worker_base_ms) pos = p->worker_base_ms;
    if (p->duration_ms > 0 && pos > p->duration_ms) pos = p->duration_ms;
    pthread_mutex_unlock(&mp->lock);
    return pos < 0 ? 0 : pos;
}

int64_t player_duration_ms(const VwPlayer *p) {
    if (!p) return 0;
    return p->duration_ms > 0 ? p->duration_ms : 0;
}

int player_current_index(const VwPlayer *p) {
    if (!p) return -1;
    return current_index_locked(p);
}

const VwPlayerItem *player_current_item(const VwPlayer *p) {
    int idx = player_current_index(p);
    if (idx < 0) return NULL;
    return &p->items[idx];
}

bool player_is_live(const VwPlayer *p) { return p ? p->live : false; }

bool player_has_previous(const VwPlayer *p) {
    if (!p) return false;
    return p->order_pos > 0 || p->repeat == VW_REPEAT_ALL;
}

const char *player_error(const VwPlayer *p) { return p ? p->error : ""; }
const char *player_stream_title(const VwPlayer *p) { return p ? p->stream_title : ""; }
uint32_t player_generation(const VwPlayer *p) { return p ? p->generation : 0; }
uint32_t player_underruns(const VwPlayer *p) { (void)p; return audio_out_underruns(); }

int player_buffered_percent(const VwPlayer *p) {
    if (!p) return 0;
    VwPlayer *mp = (VwPlayer *)p;
    uint32_t avail = rb_available(&mp->pcm);
    return util_clampi((int)(avail * 100u / PCM_RING_BYTES), 0, 100);
}

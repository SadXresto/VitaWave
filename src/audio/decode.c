#include "audio/decode.h"

#include "audio/decode_internal.h"
#include "audio/audio_out.h"
#include "core/log.h"
#include "core/util.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include <mpg123.h>

static pthread_once_t s_mpg_once = PTHREAD_ONCE_INIT;
static bool           s_mpg_ok = false;

static void mpg_init_once(void) {
    int rc = mpg123_init();
    s_mpg_ok = (rc == MPG123_OK);
    if (!s_mpg_ok) LOGE("mpg123_init failed: %d", rc);
}

void decoder_global_init(void) {
    pthread_once(&s_mpg_once, mpg_init_once);
}

bool decoder_global_ready(void) { return s_mpg_ok; }

void decoder_common_init(Decoder *d, const DecoderOps *ops, int src_rate, int src_channels) {
    memset(d, 0, sizeof *d);
    d->ops = ops;
    d->src_rate = src_rate > 0 ? src_rate : VW_AUDIO_RATE;
    d->src_channels = src_channels > 0 ? src_channels : 2;
    d->duration_ms = -1;
    d->base_ms = 0;
    d->position_frames = 0;
    d->frac = 0.0;
    d->has_prev = false;
    d->queue = (int16_t *)malloc((size_t)DEC_QUEUE_FRAMES * 2 * sizeof(int16_t));
    d->q_head = 0;
    d->q_count = 0;
    if (!d->queue) LOGE("decoder: output queue allocation failed");
}

void decoder_reset_converter(Decoder *d) {
    d->frac = 0.0;
    d->has_prev = false;
    d->prev[0] = d->prev[1] = 0;
    d->q_head = 0;
    d->q_count = 0;
}

void decoder_mark_seek(Decoder *d, int64_t ms) {
    d->base_ms = ms < 0 ? 0 : ms;
    d->position_frames = 0;
    decoder_reset_converter(d);
}

int decoder_queue_count(const Decoder *d) { return d->q_count; }

void decoder_convert_push(Decoder *d, const int16_t *src, int src_frames, int *consumed) {
    *consumed = 0;
    if (!d || !d->queue || src_frames <= 0) return;
    const int ch = d->src_channels;

    // Fast path: 48 kHz stereo needs no conversion at all.
    if (d->src_rate == VW_AUDIO_RATE && ch == 2) {
        for (int i = 0; i < src_frames; ++i) {
            if (d->q_count >= DEC_QUEUE_FRAMES) break;
            int idx = (d->q_head + d->q_count) * 2;
            d->queue[idx + 0] = src[i * 2 + 0];
            d->queue[idx + 1] = src[i * 2 + 1];
            d->q_count++;
            (*consumed)++;
        }
        return;
    }

    const double step = (double)d->src_rate / (double)VW_AUDIO_RATE;
    for (int i = 0; i < src_frames; ++i) {
        int16_t cur[2];
        if (ch == 1) {
            cur[0] = cur[1] = src[i];
        } else {
            cur[0] = src[i * ch + 0];
            cur[1] = src[i * ch + 1];
        }
        if (!d->has_prev) {
            d->prev[0] = cur[0];
            d->prev[1] = cur[1];
            d->has_prev = true;
        }
        bool full = false;
        while (d->frac < 1.0) {
            if (d->q_count >= DEC_QUEUE_FRAMES) {
                full = true;
                break;
            }
            float t = (float)d->frac;
            float l = (float)d->prev[0] + ((float)cur[0] - (float)d->prev[0]) * t;
            float r = (float)d->prev[1] + ((float)cur[1] - (float)d->prev[1]) * t;
            int idx = (d->q_head + d->q_count) * 2;
            d->queue[idx + 0] = (int16_t)l;
            d->queue[idx + 1] = (int16_t)r;
            d->q_count++;
            d->frac += step;
        }
        if (full) break;  // the partially consumed frame is resumed next call
        d->frac -= 1.0;
        d->prev[0] = cur[0];
        d->prev[1] = cur[1];
        (*consumed)++;
    }
}

int decoder_queue_pop(Decoder *d, int16_t *out, int max_frames) {
    if (!d || !d->queue || d->q_count <= 0 || max_frames <= 0) return 0;
    int n = d->q_count < max_frames ? d->q_count : max_frames;
    int first = DEC_QUEUE_FRAMES - d->q_head;
    if (first > n) first = n;
    memcpy(out, d->queue + (size_t)d->q_head * 2, (size_t)first * 4);
    if (n > first)
        memcpy(out + (size_t)first * 2, d->queue, (size_t)(n - first) * 4);
    d->q_head = (d->q_head + n) % DEC_QUEUE_FRAMES;
    d->q_count -= n;
    return n;
}

int decoder_feed_native(Decoder *d, const int16_t *native, int native_count, int *native_read,
                        int16_t *out, int max_frames) {
    int produced = 0;
    while (produced < max_frames) {
        int n = decoder_queue_pop(d, out + (size_t)produced * 2, max_frames - produced);
        produced += n;
        if (produced >= max_frames) break;
        if (*native_read >= native_count) break;
        if (n == 0) {
            int consumed = 0;
            decoder_convert_push(d, native + (size_t)(*native_read) * d->src_channels,
                                 native_count - *native_read, &consumed);
            *native_read += consumed;
            if (consumed == 0 && decoder_queue_count(d) == 0) break;  // no progress
        }
    }
    return produced;
}

void decoder_set_error(Decoder *d, const char *msg) {
    if (!d) return;
    util_copy(d->error, sizeof d->error, msg ? msg : "");
}

const char *decoder_error(Decoder *d) { return d ? d->error : ""; }

bool decoder_get_info(Decoder *d, DecoderInfo *out) {
    if (!d || !out) return false;
    out->sample_rate = d->src_rate;
    out->channels = d->src_channels;
    out->bitrate_kbps = d->bitrate_kbps;
    out->duration_ms = d->duration_ms;
    return true;
}

int decoder_read(Decoder *d, int16_t *out, int max_frames) {
    if (!d || !d->ops || !d->ops->read_frames) return DEC_ERROR;
    int n = d->ops->read_frames(d, out, max_frames);
    if (n > 0) d->position_frames += n;
    return n;
}

bool decoder_seek_ms(Decoder *d, int64_t ms) {
    if (!d) return false;
    bool ok = false;
    if (d->ops && d->ops->seek_ms) ok = d->ops->seek_ms(d, ms);
    if (!ok) return false;
    decoder_mark_seek(d, ms);
    return true;
}

int64_t decoder_position_ms(Decoder *d) {
    if (!d) return 0;
    return d->base_ms + (int64_t)d->position_frames * 1000 / VW_AUDIO_RATE;
}

int64_t decoder_duration_ms(Decoder *d) { return d ? d->duration_ms : -1; }
bool decoder_is_seekable(Decoder *d) { return d ? d->seekable : false; }

void decoder_close(Decoder *d) {
    if (!d) return;
    if (d->ops && d->ops->close) d->ops->close(d);
    free(d->queue);
    free(d);
}

static bool file_is(const char *path, const char *ext) {
    return util_ext_ieq(util_extension(path), ext);
}

Decoder *decoder_open_file(const char *path) {
    decoder_global_init();
    if (!path || !*path) return NULL;
    Decoder *d = NULL;
    if (file_is(path, "mp3") || file_is(path, "mp2") || file_is(path, "mpga")) {
        d = decode_mp3_open_file(path);
    } else if (file_is(path, "flac")) {
        d = decode_flac_open(path);
    } else if (file_is(path, "wav") || file_is(path, "wave")) {
        d = decode_wav_open(path);
    } else if (file_is(path, "ogg") || file_is(path, "oga")) {
        d = decode_vorbis_open(path);
    } else if (file_is(path, "aif") || file_is(path, "aiff")) {
        d = decode_aiff_open(path);
    } else {
        // Unknown extension: sniff the containers we support, in turn.
        d = decode_mp3_open_file(path);
        if (!d) d = decode_flac_open(path);
        if (!d) d = decode_wav_open(path);
        if (!d) d = decode_vorbis_open(path);
        if (!d) d = decode_aiff_open(path);
    }
    if (!d) LOGE("decoder: cannot open %s", path);
    return d;
}

Decoder *decoder_open_mp3_stream(DecoderReadFn read, void *ctx) {
    decoder_global_init();
    return decode_mp3_open_stream(read, ctx);
}

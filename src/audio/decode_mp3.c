#include "audio/decode_internal.h"

#include "audio/audio_out.h"
#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include <mpg123.h>

typedef struct {
    Decoder         base;
    mpg123_handle  *mh;
    bool            stream;
    DecoderReadFn   read;
    void           *ctx;
} Mp3Dec;

static mpg123_ssize_t mp3_stream_read(void *handle, void *buf, size_t count) {
    Mp3Dec *m = (Mp3Dec *)handle;
    if (!m->read) return 0;
    int n = m->read(m->ctx, buf, (int)count);
    if (n < 0) return -1;
    return (mpg123_ssize_t)n;
}

static off_t mp3_stream_seek(void *handle, off_t offset, int whence) {
    (void)handle;
    (void)offset;
    (void)whence;
    return -1;  // live streams are not seekable
}

static int mp3_read_frames(Decoder *d, int16_t *out, int max_frames) {
    Mp3Dec *m = (Mp3Dec *)d;
    if (!m->mh) return DEC_ERROR;
    // mpg123 reports the first frame of a stream as MPG123_NEW_FORMAT with no
    // samples yet, and MPG123_NEED_MORE while it waits on the reader. Both used
    // to fall through as "0 frames", which the player reads as end of stream -
    // so every station errored out the instant it was selected. Ask again
    // instead of treating "not yet" as "finished".
    for (int attempt = 0; attempt < 64; ++attempt) {
        size_t done = 0;
        int rc = mpg123_read(m->mh, (unsigned char *)out, (size_t)max_frames * 4, &done);
        int frames = (int)(done / 4);
        if (rc == MPG123_OK) {
            if (frames > 0) return frames;
            continue;
        }
        if (rc == MPG123_NEW_FORMAT) {
            long rate = 0;
            int ch = 0, enc = 0;
            if (mpg123_getformat(m->mh, &rate, &ch, &enc) == MPG123_OK) {
                if (rate > 0 && (int)rate != d->src_rate) {
                    d->src_rate = (int)rate;
                    // The format changed under us: start the resampler clean.
                    decoder_reset_converter(d);
                }
                if (ch > 0) d->src_channels = ch;
            }
            if (frames > 0) return frames;
            continue;
        }
        if (rc == MPG123_DONE) return DEC_EOF;
        if (rc == MPG123_NEED_MORE) continue;
        if (rc == MPG123_ERR) {
            const char *msg = mpg123_strerror(m->mh);
            LOGW("mpg123_read: %s", msg ? msg : "decode error");
            decoder_set_error(d, msg && *msg ? msg : "MP3 decode error");
            return DEC_ERROR;
        }
        if (frames > 0) return frames;
    }
    return DEC_AGAIN;  // no data yet; the player will retry shortly
}

static bool mp3_seek_ms(Decoder *d, int64_t ms) {
    Mp3Dec *m = (Mp3Dec *)d;
    if (!m->mh || d->stream) return false;
    off_t sample = (off_t)((int64_t)d->src_rate * ms / 1000);
    off_t got = mpg123_seek(m->mh, sample, SEEK_SET);
    if (got < 0) {
        LOGW("mpg123_seek failed: %s", mpg123_strerror(m->mh));
        return false;
    }
    return true;
}

static void mp3_close(Decoder *d) {
    Mp3Dec *m = (Mp3Dec *)d;
    if (m->mh) {
        mpg123_close(m->mh);
        mpg123_delete(m->mh);
        m->mh = NULL;
    }
    free(m);
}

static const DecoderOps kMp3Ops = {mp3_read_frames, mp3_seek_ms, mp3_close};

static mpg123_handle *mp3_create(void) {
    int err = 0;
    mpg123_handle *mh = mpg123_new(NULL, &err);
    if (!mh) {
        LOGE("mpg123_new failed: %d", err);
        return NULL;
    }
    mpg123_format_none(mh);
    int rc = mpg123_format(mh, VW_AUDIO_RATE, MPG123_STEREO, MPG123_ENC_SIGNED_16);
    if (rc != MPG123_OK) {
        LOGW("mpg123_format(48000, stereo, s16) failed: %d", rc);
        mpg123_format_all(mh);
    }
    // The audio engine only ever consumes 48 kHz stereo s16. Ask mpg123 to
    // deliver exactly that even for 22/44.1 kHz mono stations, instead of
    // assuming its format table accepted our request.
    mpg123_param(mh, MPG123_FORCE_RATE, VW_AUDIO_RATE, 0.0);
    mpg123_param(mh, MPG123_ADD_FLAGS, MPG123_FORCE_SEEKABLE | MPG123_FORCE_STEREO, 0.0);
    return mh;
}

Decoder *decode_mp3_open_file(const char *path) {
    mpg123_handle *mh = mp3_create();
    if (!mh) return NULL;
    int rc = mpg123_open(mh, path);
    if (rc != MPG123_OK) {
        LOGE("mpg123_open(%s): %s", path, mpg123_strerror(mh));
        mpg123_delete(mh);
        return NULL;
    }
    long rate = 0;
    int ch = 0, enc = 0;
    if (mpg123_getformat(mh, &rate, &ch, &enc) != MPG123_OK) {
        // Still fine: the first decoded frame reports the format.
        rate = VW_AUDIO_RATE;
        ch = 2;
    }

    Mp3Dec *m = (Mp3Dec *)calloc(1, sizeof(Mp3Dec));
    if (!m) {
        mpg123_close(mh);
        mpg123_delete(mh);
        return NULL;
    }
    decoder_common_init(&m->base, &kMp3Ops, (int)(rate > 0 ? rate : VW_AUDIO_RATE),
                        ch > 0 ? ch : 2);
    m->mh = mh;
    m->stream = false;
    m->base.seekable = true;

    // Building the seek index once gives an accurate duration and sample
    // accurate seeking for VBR files. This runs on the decode thread.
    if (mpg123_scan(mh) == MPG123_OK) {
        off_t len = mpg123_length(mh);
        if (len > 0 && rate > 0) m->base.duration_ms = (int64_t)len * 1000 / (int64_t)rate;
    }
    return &m->base;
}

Decoder *decode_mp3_open_stream(DecoderReadFn read, void *ctx) {
    mpg123_handle *mh = mp3_create();
    if (!mh) return NULL;
    Mp3Dec *m = (Mp3Dec *)calloc(1, sizeof(Mp3Dec));
    if (!m) {
        mpg123_delete(mh);
        return NULL;
    }
    m->read = read;
    m->ctx = ctx;
    m->stream = true;
    m->mh = mh;

    mpg123_replace_reader_handle(mh, mp3_stream_read, mp3_stream_seek, NULL);
    int rc = mpg123_open_handle(mh, m);
    if (rc != MPG123_OK) {
        LOGE("mpg123_open_handle: %s", mpg123_strerror(mh));
        mpg123_delete(mh);
        free(m);
        return NULL;
    }
    decoder_common_init(&m->base, &kMp3Ops, VW_AUDIO_RATE, 2);
    m->base.stream = true;
    m->base.seekable = false;
    m->base.duration_ms = -1;
    return &m->base;
}

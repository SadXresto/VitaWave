#include "audio/decode_internal.h"

#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <FLAC/stream_decoder.h>

#define FLAC_MAX_BLOCK 8192

typedef struct {
    Decoder              base;
    FLAC__StreamDecoder *sd;
    FILE                *f;
    int16_t             *pending;      // native frames, converted to s16
    int                  pending_cap;  // in frames
    int                  pending_count;
    int                  pending_read;
    uint64_t             total_samples;
    int                  bits;
} FlacDec;

static FLAC__StreamDecoderWriteStatus flac_write(const FLAC__StreamDecoder *sd,
                                                 const FLAC__Frame *frame,
                                                 const FLAC__int32 *const buffer[],
                                                 void *client_data) {
    (void)sd;
    FlacDec *d = (FlacDec *)client_data;
    int ch = d->base.src_channels;
    int frames = (int)frame->header.blocksize;
    if (frames > d->pending_cap) frames = d->pending_cap;

    int shift = d->bits - 16;
    if (shift < 0) shift = 0;
    for (int i = 0; i < frames; ++i) {
        for (int c = 0; c < ch; ++c) {
            int32_t v = buffer[c][i];
            if (shift > 0) v >>= shift;
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            d->pending[i * ch + c] = (int16_t)v;
        }
    }
    d->pending_count = frames;
    d->pending_read = 0;
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static void flac_error(const FLAC__StreamDecoder *sd, FLAC__StreamDecoderErrorStatus status,
                       void *client_data) {
    (void)sd;
    (void)client_data;
    LOGW("flac decode error: %d", (int)status);
}

static int flac_read(Decoder *d, int16_t *out, int max_frames) {
    FlacDec *f = (FlacDec *)d;
    int produced = 0;
    while (produced < max_frames) {
        if (f->pending_read >= f->pending_count) {
            f->pending_count = f->pending_read = 0;
            if (!FLAC__stream_decoder_process_single(f->sd)) {
                if (FLAC__stream_decoder_get_state(f->sd) == FLAC__STREAM_DECODER_END_OF_STREAM)
                    return produced > 0 ? produced : DEC_EOF;
                return produced > 0 ? produced : DEC_ERROR;
            }
            if (f->pending_count == 0) continue;  // metadata block, no audio yet
        }
        int before = produced;
        produced += decoder_feed_native(d, f->pending, f->pending_count, &f->pending_read,
                                        out + (size_t)produced * 2, max_frames - produced);
        if (produced == before && f->pending_read < f->pending_count) break;
    }
    return produced;
}

static bool flac_seek(Decoder *d, int64_t ms) {
    FlacDec *f = (FlacDec *)d;
    if (!f->sd) return false;
    uint64_t sample = (uint64_t)((int64_t)d->src_rate * ms / 1000);
    if (f->total_samples && sample >= f->total_samples) sample = f->total_samples - 1;
    f->pending_count = f->pending_read = 0;
    if (!FLAC__stream_decoder_seek_absolute(f->sd, sample)) {
        LOGW("flac seek failed");
        return false;
    }
    f->pending_count = f->pending_read = 0;
    return true;
}

static void flac_close(Decoder *d) {
    FlacDec *f = (FlacDec *)d;
    if (f->sd) {
        FLAC__stream_decoder_finish(f->sd);
        FLAC__stream_decoder_delete(f->sd);
        f->sd = NULL;
    }
    if (f->f) fclose(f->f);
    free(f->pending);
    free(f);
}

static const DecoderOps kFlacOps = {flac_read, flac_seek, flac_close};

Decoder *decode_flac_open(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;

    // STREAMINFO must be read before handing the file to libFLAC: sharing the
    // FILE* and seeking behind the decoder's back would corrupt its position.
    unsigned char hdr[42];
    if (fread(hdr, 1, sizeof hdr, f) != sizeof hdr || memcmp(hdr, "fLaC", 4) != 0) {
        fclose(f);
        return NULL;
    }
    const unsigned char *p = hdr + 8;
    uint32_t rate = ((uint32_t)p[10] << 12) | ((uint32_t)p[11] << 4) | ((uint32_t)p[12] >> 4);
    uint32_t channels = ((p[12] >> 1) & 0x07) + 1;
    uint32_t bits = (uint32_t)(((p[12] & 0x01) << 4) | ((p[13] >> 4) & 0x0F)) + 1;
    uint64_t total = ((uint64_t)(p[13] & 0x0F) << 32) | ((uint64_t)p[14] << 24) |
                     ((uint64_t)p[15] << 16) | ((uint64_t)p[16] << 8) | (uint64_t)p[17];
    if (rate == 0 || channels == 0 || channels > 2 || bits < 4 || bits > 32) {
        LOGE("flac: unsupported stream info in %s (rate=%u ch=%u bits=%u)", path, rate, channels,
             bits);
        fclose(f);
        return NULL;
    }
    fseek(f, 0, SEEK_SET);

    FlacDec *fl = (FlacDec *)calloc(1, sizeof(FlacDec));
    if (!fl) {
        fclose(f);
        return NULL;
    }
    fl->f = f;
    fl->bits = (int)bits;
    fl->sd = FLAC__stream_decoder_new();
    if (!fl->sd) {
        fclose(f);
        free(fl);
        return NULL;
    }
    FLAC__stream_decoder_set_md5_checking(fl->sd, false);
    FLAC__StreamDecoderInitStatus st =
        FLAC__stream_decoder_init_FILE(fl->sd, f, flac_write, NULL, flac_error, fl);
    if (st != FLAC__STREAM_DECODER_INIT_STATUS_OK) {
        LOGE("flac init failed (%d): %s", (int)st, path);
        FLAC__stream_decoder_delete(fl->sd);
        fclose(f);
        free(fl);
        return NULL;
    }
    if (!FLAC__stream_decoder_process_until_end_of_metadata(fl->sd)) {
        LOGW("flac: metadata parse failed in %s", path);
        FLAC__stream_decoder_finish(fl->sd);
        FLAC__stream_decoder_delete(fl->sd);
        fclose(f);
        free(fl);
        return NULL;
    }

    fl->total_samples = total;
    fl->pending_cap = FLAC_MAX_BLOCK;
    fl->pending = (int16_t *)malloc((size_t)fl->pending_cap * channels * sizeof(int16_t));
    if (!fl->pending) {
        FLAC__stream_decoder_finish(fl->sd);
        FLAC__stream_decoder_delete(fl->sd);
        fclose(f);
        free(fl);
        return NULL;
    }

    decoder_common_init(&fl->base, &kFlacOps, (int)rate, (int)channels);
    fl->base.seekable = true;
    if (fl->total_samples)
        fl->base.duration_ms = (int64_t)fl->total_samples * 1000 / (int64_t)rate;
    LOGI("flac: %s %u Hz %u ch %u bit", path, rate, channels, bits);
    return &fl->base;
}

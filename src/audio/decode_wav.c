#include "audio/decode_internal.h"

#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WAV_CHUNK_FRAMES 2048

typedef struct {
    Decoder base;
    FILE   *f;
    int     format;        // 1 = PCM, 3 = IEEE float
    int     bits;
    int64_t data_start;
    int64_t frames_total;
    int16_t native[WAV_CHUNK_FRAMES * 2];
    unsigned char raw[WAV_CHUNK_FRAMES * 2 * 4];
    int     native_count;
    int     native_read;
} WavDec;

static uint32_t rd_u32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static uint16_t rd_u16(const unsigned char *p) {
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
}

static int16_t clamp16(int32_t v) {
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (int16_t)v;
}

static void convert_frames(const WavDec *w, const unsigned char *src, int frames, int16_t *dst) {
    int ch = w->base.src_channels;
    int bytes = w->bits / 8;
    int n = frames * ch;
    for (int i = 0; i < n; ++i) {
        const unsigned char *p = src + (size_t)i * bytes;
        int16_t v;
        if (w->format == 3 && w->bits == 32) {
            float f;
            memcpy(&f, p, 4);
            float s = f * 32767.f;
            if (s > 32767.f) s = 32767.f;
            if (s < -32768.f) s = -32768.f;
            v = (int16_t)s;
        } else if (w->bits == 8) {
            v = (int16_t)(((int)p[0] - 128) << 8);
        } else if (w->bits == 16) {
            v = (int16_t)(p[0] | (p[1] << 8));
        } else if (w->bits == 24) {
            int32_t s = (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 |
                                  (uint32_t)p[2] << 24);
            v = (int16_t)(s >> 16);
        } else if (w->bits == 32) {
            v = clamp16((int32_t)rd_u32(p) >> 16);
        } else {
            v = 0;
        }
        dst[i] = v;
    }
}

static int wav_read(Decoder *d, int16_t *out, int max_frames) {
    WavDec *w = (WavDec *)d;
    if (!w->f) return DEC_ERROR;
    int frame_bytes = d->src_channels * w->bits / 8;
    if (frame_bytes <= 0) return DEC_ERROR;

    int produced = 0;
    while (produced < max_frames) {
        if (w->native_read >= w->native_count) {
            size_t got = fread(w->raw, (size_t)frame_bytes, WAV_CHUNK_FRAMES, w->f);
            if (got == 0) return produced > 0 ? produced : (feof(w->f) ? DEC_EOF : DEC_ERROR);
            convert_frames(w, w->raw, (int)got, w->native);
            w->native_count = (int)got;
            w->native_read = 0;
        }
        int before = produced;
        produced += decoder_feed_native(d, w->native, w->native_count, &w->native_read,
                                        out + (size_t)produced * 2, max_frames - produced);
        if (produced == before && w->native_read < w->native_count) break;  // stuck
    }
    return produced;
}

static bool wav_seek(Decoder *d, int64_t ms) {
    WavDec *w = (WavDec *)d;
    if (!w->f) return false;
    int64_t frame = ms * d->src_rate / 1000;
    if (frame < 0) frame = 0;
    if (frame > w->frames_total) frame = w->frames_total;
    int frame_bytes = d->src_channels * w->bits / 8;
    if (fseek(w->f, (long)(w->data_start + frame * frame_bytes), SEEK_SET) != 0) return false;
    w->native_count = w->native_read = 0;
    return true;
}

static void wav_close(Decoder *d) {
    WavDec *w = (WavDec *)d;
    if (w->f) fclose(w->f);
    free(w);
}

static const DecoderOps kWavOps = {wav_read, wav_seek, wav_close};

Decoder *decode_wav_open(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    unsigned char hdr[12];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) != 0 ||
        memcmp(hdr + 8, "WAVE", 4) != 0) {
        fclose(f);
        return NULL;
    }

    int format = 0, bits = 0, channels = 0, rate = 0;
    int64_t data_start = -1, data_bytes = 0;
    unsigned char chunk[8];
    while (fread(chunk, 1, 8, f) == 8) {
        uint32_t size = rd_u32(chunk + 4);
        if (memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char fmt[64];
            size_t take = size < sizeof fmt ? size : sizeof fmt;
            if (fread(fmt, 1, take, f) != take) break;
            format = rd_u16(fmt);
            channels = rd_u16(fmt + 2);
            rate = (int)rd_u32(fmt + 4);
            bits = rd_u16(fmt + 14);
            if (format == 0xFFFE && take >= 26) format = rd_u16(fmt + 24);  // sub format
            if (size > take) fseek(f, (long)(size - take), SEEK_CUR);
        } else if (memcmp(chunk, "data", 4) == 0) {
            data_start = ftell(f);
            data_bytes = size;
            break;
        } else {
            if (size & 1u) size++;
            fseek(f, (long)size, SEEK_CUR);
        }
    }

    if (data_start < 0 || rate <= 0 || channels <= 0 || channels > 2 ||
        (format != 1 && format != 3) ||
        (bits != 8 && bits != 16 && bits != 24 && bits != 32)) {
        LOGW("wav: unsupported layout in %s (fmt=%d bits=%d ch=%d rate=%d)", path, format, bits,
             channels, rate);
        fclose(f);
        return NULL;
    }

    int frame_bytes = channels * bits / 8;
    int64_t frames = frame_bytes > 0 ? data_bytes / frame_bytes : 0;
    if (frames <= 2) {
        fclose(f);
        return NULL;
    }

    WavDec *w = (WavDec *)calloc(1, sizeof(WavDec));
    if (!w) {
        fclose(f);
        return NULL;
    }
    decoder_common_init(&w->base, &kWavOps, rate, channels);
    w->f = f;
    w->format = format;
    w->bits = bits;
    w->data_start = data_start;
    w->frames_total = frames;
    w->base.seekable = true;
    w->base.duration_ms = frames * 1000 / rate;
    return &w->base;
}

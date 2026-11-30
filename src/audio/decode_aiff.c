// AIFF / AIFF-C (PCM) backend. The decoder front end wants 48 kHz stereo s16,
// so this only has to produce native-rate frames and let the common converter
// handle resampling, exactly like the WAV backend.
#include "audio/decode_internal.h"

#include "core/log.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AIFF_CHUNK_FRAMES 2048

typedef struct {
    Decoder base;
    FILE   *f;
    int     bits;
    bool    little;        // AIFC "sowt" (little endian) instead of big endian
    int64_t data_start;
    int64_t frames_total;
    int16_t native[AIFF_CHUNK_FRAMES * 2];
    unsigned char raw[AIFF_CHUNK_FRAMES * 2 * 4];
    int     native_count;
    int     native_read;
} AiffDec;

static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}
static uint16_t be16(const unsigned char *p) {
    return (uint16_t)(((uint32_t)p[0] << 8) | (uint32_t)p[1]);
}

// AIFF stores the sample rate as an 80-bit IEEE 754 extended float.
static double extended_to_double(const unsigned char *p) {
    int sign = (p[0] & 0x80) ? -1 : 1;
    int exp = ((p[0] & 0x7F) << 8) | p[1];
    uint64_t mant = 0;
    for (int i = 0; i < 8; ++i) mant = (mant << 8) | p[2 + i];
    if (exp == 0 && mant == 0) return 0.0;
    return sign * ldexp((double)mant, exp - 16383 - 63);
}

static void convert_frames(const AiffDec *a, const unsigned char *src, int frames, int16_t *dst) {
    int ch = a->base.src_channels;
    int bytes = a->bits / 8;
    int n = frames * ch;
    for (int i = 0; i < n; ++i) {
        const unsigned char *p = src + (size_t)i * bytes;
        int16_t v = 0;
        if (a->bits == 8) {
            // AIFF 8-bit samples are signed, unlike WAV's unsigned bytes.
            v = (int16_t)((int8_t)p[0] << 8);
        } else if (a->bits == 16) {
            v = a->little ? (int16_t)(p[0] | (p[1] << 8))
                          : (int16_t)(be16(p));
        } else if (a->bits == 24) {
            int32_t s = a->little
                            ? (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 |
                                        (uint32_t)p[2] << 24)
                            : (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
                                        (uint32_t)p[2] << 8);
            v = (int16_t)(s >> 16);
        } else if (a->bits == 32) {
            int32_t s = a->little ? (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                                              ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24))
                                  : (int32_t)be32(p);
            int32_t t = s >> 16;
            if (t > 32767) t = 32767;
            if (t < -32768) t = -32768;
            v = (int16_t)t;
        }
        dst[i] = v;
    }
}

static int aiff_read(Decoder *d, int16_t *out, int max_frames) {
    AiffDec *a = (AiffDec *)d;
    if (!a->f) return DEC_ERROR;
    int frame_bytes = d->src_channels * a->bits / 8;
    if (frame_bytes <= 0) return DEC_ERROR;

    int produced = 0;
    while (produced < max_frames) {
        if (a->native_read >= a->native_count) {
            size_t got = fread(a->raw, (size_t)frame_bytes, AIFF_CHUNK_FRAMES, a->f);
            if (got == 0) return produced > 0 ? produced : (feof(a->f) ? DEC_EOF : DEC_ERROR);
            convert_frames(a, a->raw, (int)got, a->native);
            a->native_count = (int)got;
            a->native_read = 0;
        }
        int before = produced;
        produced += decoder_feed_native(d, a->native, a->native_count, &a->native_read,
                                       out + (size_t)produced * 2, max_frames - produced);
        if (produced == before && a->native_read < a->native_count) break;   // stuck
    }
    return produced;
}

static bool aiff_seek(Decoder *d, int64_t ms) {
    AiffDec *a = (AiffDec *)d;
    if (!a->f) return false;
    int64_t frame = ms * d->src_rate / 1000;
    if (frame < 0) frame = 0;
    if (frame > a->frames_total) frame = a->frames_total;
    int frame_bytes = d->src_channels * a->bits / 8;
    if (fseek(a->f, (long)(a->data_start + frame * frame_bytes), SEEK_SET) != 0) return false;
    a->native_count = a->native_read = 0;
    return true;
}

static void aiff_close(Decoder *d) {
    AiffDec *a = (AiffDec *)d;
    if (a->f) fclose(a->f);
    free(a);
}

static const DecoderOps kAiffOps = {aiff_read, aiff_seek, aiff_close};

Decoder *decode_aiff_open(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;

    unsigned char hdr[12];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "FORM", 4) != 0 ||
        (memcmp(hdr + 8, "AIFF", 4) != 0 && memcmp(hdr + 8, "AIFC", 4) != 0)) {
        fclose(f);
        return NULL;
    }
    bool aifc = memcmp(hdr + 8, "AIFC", 4) == 0;

    int channels = 0, bits = 0, rate = 0;
    int64_t frames_total = 0, data_start = -1;
    unsigned char chunk[8];
    while (fread(chunk, 1, 8, f) == 8) {
        uint32_t size = be32(chunk + 4);
        if (memcmp(chunk, "COMM", 4) == 0) {
            unsigned char comm[64];
            size_t take = size < sizeof comm ? size : sizeof comm;
            if (fread(comm, 1, take, f) != take) break;
            if (take < 18) break;
            channels = be16(comm);
            frames_total = (int64_t)be32(comm + 2);
            bits = be16(comm + 6);
            double r = extended_to_double(comm + 8);
            rate = (int)(r + 0.5);
            if (aifc && take >= 22) {
                // Compression type: NONE/twos are big endian, sowt is little.
                if (memcmp(comm + 18, "sowt", 4) == 0) {
                    // handled below
                }
                if (memcmp(comm + 18, "sowt", 4) != 0 &&
                    memcmp(comm + 18, "NONE", 4) != 0 && memcmp(comm + 18, "twos", 4) != 0) {
                    LOGW("aiff: unsupported compression %.4s in %s", comm + 18, path);
                    fclose(f);
                    return NULL;
                }
            }
            if (size > take) fseek(f, (long)(size - take), SEEK_CUR);
        } else if (memcmp(chunk, "SSND", 4) == 0) {
            unsigned char ssnd[8];
            if (fread(ssnd, 1, 8, f) != 8) break;
            uint32_t offset = be32(ssnd);
            if (size >= 8 + offset) fseek(f, (long)offset, SEEK_CUR);
            data_start = ftell(f);
            break;
        } else {
            if (size & 1u) size++;
            fseek(f, (long)size, SEEK_CUR);
        }
    }

    bool little = false;
    if (aifc) {
        // Re-read the compression id cheaply: only sowt changes the byte order.
        long pos = ftell(f);
        fseek(f, 12, SEEK_SET);
        unsigned char c[8];
        while (fread(c, 1, 8, f) == 8) {
            uint32_t size = be32(c + 4);
            if (memcmp(c, "COMM", 4) == 0) {
                unsigned char comm[64];
                size_t take = size < sizeof comm ? size : sizeof comm;
                if (fread(comm, 1, take, f) == take && take >= 22)
                    little = (memcmp(comm + 18, "sowt", 4) == 0);
                break;
            }
            if (size & 1u) size++;
            fseek(f, (long)size, SEEK_CUR);
        }
        fseek(f, pos, SEEK_SET);
    }

    if (data_start < 0 || rate <= 0 || channels <= 0 || channels > 2 ||
        (bits != 8 && bits != 16 && bits != 24 && bits != 32)) {
        LOGW("aiff: unsupported layout in %s (bits=%d ch=%d rate=%d)", path, bits, channels, rate);
        fclose(f);
        return NULL;
    }

    int frame_bytes = channels * bits / 8;
    if (frame_bytes <= 0) {
        fclose(f);
        return NULL;
    }
    if (frames_total <= 0) {
        fseek(f, 0, SEEK_END);
        frames_total = (ftell(f) - data_start) / frame_bytes;
    }
    if (frames_total <= 2) {
        fclose(f);
        return NULL;
    }

    AiffDec *a = (AiffDec *)calloc(1, sizeof(AiffDec));
    if (!a) {
        fclose(f);
        return NULL;
    }
    decoder_common_init(&a->base, &kAiffOps, rate, channels);
    a->f = f;
    a->bits = bits;
    a->little = little;
    a->data_start = data_start;
    a->frames_total = frames_total;
    a->base.seekable = true;
    a->base.duration_ms = frames_total * 1000 / rate;
    LOGI("aiff: %s %d Hz %d ch %d bit (%s)", path, rate, channels, bits,
         little ? "little" : "big");
    return &a->base;
}

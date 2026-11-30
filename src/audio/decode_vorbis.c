#include "audio/decode_internal.h"

#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vorbis/vorbisfile.h>

#define VORBIS_CHUNK_FRAMES 2048

typedef struct {
    Decoder        base;
    FILE          *f;
    OggVorbis_File vf;
    bool           opened;
    int16_t        native[VORBIS_CHUNK_FRAMES * 2];
    int            native_count;
    int            native_read;
} VorbisDec;

static int vorbis_read(Decoder *d, int16_t *out, int max_frames) {
    VorbisDec *v = (VorbisDec *)d;
    if (!v->opened) return DEC_ERROR;
    int produced = 0;
    while (produced < max_frames) {
        if (v->native_read >= v->native_count) {
            int bs = 0;
            long got = ov_read(&v->vf, (char *)v->native, (int)sizeof v->native, 0, 2, 1, &bs);
            if (got == 0) return produced > 0 ? produced : DEC_EOF;
            if (got < 0) {
                LOGW("ov_read error: %ld", got);
                return produced > 0 ? produced : DEC_ERROR;
            }
            v->native_count = (int)(got / (d->src_channels * 2));
            v->native_read = 0;
            if (v->native_count == 0) continue;
        }
        int before = produced;
        produced += decoder_feed_native(d, v->native, v->native_count, &v->native_read,
                                        out + (size_t)produced * 2, max_frames - produced);
        if (produced == before && v->native_read < v->native_count) break;
    }
    return produced;
}

static bool vorbis_seek(Decoder *d, int64_t ms) {
    VorbisDec *v = (VorbisDec *)d;
    if (!v->opened) return false;
    ogg_int64_t sample = (ogg_int64_t)d->src_rate * ms / 1000;
    if (ov_pcm_seek(&v->vf, sample) != 0) return false;
    v->native_count = v->native_read = 0;
    return true;
}

static void vorbis_close(Decoder *d) {
    VorbisDec *v = (VorbisDec *)d;
    if (v->opened) {
        ov_clear(&v->vf);  // closes the FILE opened through ov_open
        v->f = NULL;
        v->opened = false;
    }
    if (v->f) fclose(v->f);
    free(v);
}

static const DecoderOps kVorbisOps = {vorbis_read, vorbis_seek, vorbis_close};

Decoder *decode_vorbis_open(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    VorbisDec *v = (VorbisDec *)calloc(1, sizeof(VorbisDec));
    if (!v) {
        fclose(f);
        return NULL;
    }
    v->f = f;
    if (ov_open(f, &v->vf, NULL, 0) != 0) {
        LOGW("vorbis: not an Ogg Vorbis file: %s", path);
        fclose(f);
        free(v);
        return NULL;
    }
    v->opened = true;
    vorbis_info *vi = ov_info(&v->vf, -1);
    if (!vi || vi->channels <= 0 || vi->channels > 2 || vi->rate <= 0) {
        LOGW("vorbis: unsupported stream in %s", path);
        ov_clear(&v->vf);
        free(v);
        return NULL;
    }
    decoder_common_init(&v->base, &kVorbisOps, vi->rate, vi->channels);
    v->base.seekable = true;
    double total = ov_time_total(&v->vf, -1);
    if (total > 0.0) v->base.duration_ms = (int64_t)(total * 1000.0);
    return &v->base;
}

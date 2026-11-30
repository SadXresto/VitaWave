// Shared internals for the format backends (not part of the public API).
#ifndef VW_DECODE_INTERNAL_H
#define VW_DECODE_INTERNAL_H

#include "audio/decode.h"

// Converted output queue: large enough that one native chunk (<= 2048 frames)
// always fits, even when upsampling 8 kHz to 48 kHz (6x).
#define DEC_QUEUE_FRAMES 16384

typedef struct DecoderOps {
    int (*read_frames)(Decoder *d, int16_t *out, int max_frames);
    bool (*seek_ms)(Decoder *d, int64_t ms);
    void (*close)(Decoder *d);
} DecoderOps;

struct Decoder {
    const DecoderOps *ops;
    int     src_rate;
    int     src_channels;
    int     bitrate_kbps;
    int64_t duration_ms;
    int64_t position_frames;   // 48 kHz output frames since the last seek
    int64_t base_ms;           // position of the last seek
    bool    seekable;
    bool    stream;
    char    error[128];

    // Linear resampler / channel converter state.
    double  frac;
    int16_t prev[2];
    bool    has_prev;

    // Converted frames waiting to be handed to the audio thread.
    int16_t *queue;
    int      q_head;
    int      q_count;
};

void decoder_common_init(Decoder *d, const DecoderOps *ops, int src_rate, int src_channels);
void decoder_set_error(Decoder *d, const char *msg);
void decoder_reset_converter(Decoder *d);
void decoder_mark_seek(Decoder *d, int64_t ms);

// Converts native frames into the internal queue. Stops early when the queue is
// full; *consumed receives how many input frames were taken.
void decoder_convert_push(Decoder *d, const int16_t *src, int src_frames, int *consumed);

// Moves up to max_frames from the internal queue into out.
int decoder_queue_pop(Decoder *d, int16_t *out, int max_frames);

// Drains a native buffer through the converter into out. Returns 48 kHz frames.
int decoder_feed_native(Decoder *d, const int16_t *native, int native_count, int *native_read,
                        int16_t *out, int max_frames);

int decoder_queue_count(const Decoder *d);

Decoder *decode_mp3_open_file(const char *path);
Decoder *decode_mp3_open_stream(DecoderReadFn read, void *ctx);
Decoder *decode_wav_open(const char *path);
Decoder *decode_aiff_open(const char *path);
Decoder *decode_flac_open(const char *path);
Decoder *decode_vorbis_open(const char *path);

#endif

// VitaWave - audio decoding front end.
// Every decoder produces 48 kHz stereo signed 16-bit frames, so the audio
// engine never has to care about the source format.
#ifndef VW_DECODE_H
#define VW_DECODE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct Decoder Decoder;

typedef struct {
    int     sample_rate;    // source rate
    int     channels;       // source channels
    int     bitrate_kbps;
    int64_t duration_ms;    // -1 when unknown (live streams)
} DecoderInfo;

// Non-blocking read callback used by the streaming MP3 decoder.
// Returns bytes read, 0 on end of stream, -1 on error/cancel.
typedef int (*DecoderReadFn)(void *ctx, void *buf, int len);

#define DEC_ERROR (-1)
#define DEC_EOF    0
#define DEC_AGAIN (-2)  // no frame ready right now (network stall); retry shortly

Decoder *decoder_open_file(const char *path);           // picks backend by extension/magic
Decoder *decoder_open_mp3_stream(DecoderReadFn read, void *ctx);

bool    decoder_get_info(Decoder *d, DecoderInfo *out);
int     decoder_read(Decoder *d, int16_t *out, int max_frames);  // frames, 0 EOF, -1 error
bool    decoder_seek_ms(Decoder *d, int64_t ms);
int64_t decoder_position_ms(Decoder *d);
int64_t decoder_duration_ms(Decoder *d);
bool    decoder_is_seekable(Decoder *d);
void    decoder_close(Decoder *d);

// Last failure reported by the backend, for display. Never NULL.
const char *decoder_error(Decoder *d);

void decoder_global_init(void);

#endif

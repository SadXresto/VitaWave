// VitaWave - hardware PCM output on sceAudioOut, fed from a lock free ring
#ifndef VW_AUDIO_OUT_H
#define VW_AUDIO_OUT_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ringbuf.h"

#define VW_AUDIO_RATE     48000
#define VW_AUDIO_CHANNELS 2
#define VW_AUDIO_FRAME_BYTES 4  // stereo signed 16-bit

bool audio_out_init(RingBuf *ring);
void audio_out_shutdown(void);
void audio_out_set_volume(float volume);   // 0..1, ramped internally
float audio_out_get_volume(void);
void audio_out_set_active(bool active);    // false = stay silent (paused/stopped)
void audio_out_flush(void);                // drops queued audio (seek/stop)
uint32_t audio_out_underruns(void);
int audio_out_latency_ms(void);

#endif

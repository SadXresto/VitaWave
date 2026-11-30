#include "audio/audio_out.h"

#include "core/log.h"
#include "core/thread.h"
#include "core/util.h"

#include <math.h>
#include <string.h>

#include <psp2/audioout.h>

#define CHUNK_FRAMES 512
#define SILENCE_FRAMES 64

static int        s_port = -1;
static RingBuf   *s_ring = NULL;
static Thread     s_thread;
static volatile bool s_running = false;
static volatile bool s_active = false;
static volatile float s_target_volume = 0.85f;
static volatile uint32_t s_underruns = 0;
static volatile bool s_flush_req = false;

static int16_t s_chunk[CHUNK_FRAMES * VW_AUDIO_CHANNELS];
static int16_t s_silence[SILENCE_FRAMES * VW_AUDIO_CHANNELS];

static float s_current_gain = 0.85f;

static float volume_curve(float v) {
    // Perceptual curve: x^2.2 feels natural on the Vita's small speakers.
    v = util_clampf(v, 0.f, 1.f);
    return powf(v, 2.2f);
}

static void apply_gain(int16_t *buf, int frames, float gain) {
    if (gain >= 0.999f) return;
    int n = frames * VW_AUDIO_CHANNELS;
    for (int i = 0; i < n; ++i) {
        int v = (int)((float)buf[i] * gain);
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        buf[i] = (int16_t)v;
    }
}

static void *audio_thread(void *arg) {
    (void)arg;
    while (s_running) {
        if (s_flush_req) {
            rb_reset(s_ring);
            s_flush_req = false;
            continue;
        }
        if (!s_active) {
            thread_sleep_ms(8);
            continue;
        }

        uint32_t want = (uint32_t)(CHUNK_FRAMES * VW_AUDIO_FRAME_BYTES);
        uint32_t got = rb_read(s_ring, s_chunk, want);
        int frames = (int)(got / VW_AUDIO_FRAME_BYTES);
        if (frames < CHUNK_FRAMES) {
            memset((uint8_t *)s_chunk + got, 0, want - got);
            if (frames < CHUNK_FRAMES - 8) s_underruns++;
        }

        // Smooth volume changes so the slider does not click.
        float target = volume_curve(s_target_volume);
        if (fabsf(target - s_current_gain) > 0.0005f) {
            int n = CHUNK_FRAMES * VW_AUDIO_CHANNELS;
            float step = (target - s_current_gain) / (float)CHUNK_FRAMES;
            for (int f = 0; f < CHUNK_FRAMES; ++f) {
                s_current_gain += step;
                float g = s_current_gain;
                s_chunk[f * 2 + 0] = (int16_t)((float)s_chunk[f * 2 + 0] * g);
                s_chunk[f * 2 + 1] = (int16_t)((float)s_chunk[f * 2 + 1] * g);
            }
            (void)n;
            s_current_gain = target;
        } else {
            apply_gain(s_chunk, CHUNK_FRAMES, target);
            s_current_gain = target;
        }

        // Blocking call: this is what paces the audio clock.
        int rc = sceAudioOutOutput(s_port, s_chunk);
        if (rc < 0) {
            LOGE("sceAudioOutOutput failed: 0x%08X", (unsigned)rc);
            thread_sleep_ms(10);
        }
    }
    return NULL;
}

bool audio_out_init(RingBuf *ring) {
    memset(s_silence, 0, sizeof s_silence);
    s_ring = ring;
    s_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, CHUNK_FRAMES, VW_AUDIO_RATE,
                                 SCE_AUDIO_OUT_MODE_STEREO);
    if (s_port < 0) {
        LOGE("sceAudioOutOpenPort failed: 0x%08X", (unsigned)s_port);
        s_port = -1;
        return false;
    }
    s_running = true;
    s_active = false;
    s_current_gain = volume_curve(s_target_volume);
    if (!thread_start(&s_thread, audio_thread, NULL, "vw-audio")) {
        s_running = false;
        sceAudioOutReleasePort(s_port);
        s_port = -1;
        return false;
    }
    LOGI("audio out ready: %d Hz, %d frame chunks, volume %.0f%%", VW_AUDIO_RATE, CHUNK_FRAMES,
         s_target_volume * 100.f);
    return true;
}

void audio_out_shutdown(void) {
    s_running = false;
    s_active = false;
    if (s_thread.running) thread_join(&s_thread);
    if (s_port >= 0) {
        sceAudioOutReleasePort(s_port);
        s_port = -1;
    }
}

void audio_out_set_volume(float volume) { s_target_volume = util_clampf(volume, 0.f, 1.f); }
float audio_out_get_volume(void) { return s_target_volume; }
void audio_out_set_active(bool active) { s_active = active; }

void audio_out_flush(void) {
    if (!s_running || !s_ring) return;
    s_flush_req = true;
    // Bounded wait: the audio thread acknowledges by clearing the flag. It is
    // deliberately not unbounded so a seek during teardown cannot deadlock.
    for (int i = 0; i < 100 && s_flush_req; ++i) thread_sleep_ms(1);
}
uint32_t audio_out_underruns(void) { return s_underruns; }
int audio_out_latency_ms(void) { return CHUNK_FRAMES * 1000 / VW_AUDIO_RATE; }

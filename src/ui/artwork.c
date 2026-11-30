#include "ui/artwork.h"

#include "core/fs.h"
#include "core/log.h"
#include "core/str.h"
#include "core/thread.h"
#include "core/util.h"
#include "library/tags.h"
#include "net/http.h"
#include "net/task.h"
#include "ui/draw.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include "stb_image.h"

#include <stdlib.h>
#include <string.h>

#define ART_MAX_DIM   384      // textures above this are box filtered down
#define ART_CACHE_MAX 12
#define ART_JOBS      3

struct VwArt {
    bool           used;       // slot occupied
    bool           has_tex;
    char           key[192];
    vita2d_texture *tex;
    uint64_t       last_used;
};

typedef struct VwTask VwTask;

typedef struct {
    bool     active;
    bool     finished;
    VwTask  *task;
    char     key[192];
    char     source[512];
    uint8_t *pixels;
    int      w, h;
} ArtJob;

static VwArt      s_cache[ART_CACHE_MAX];
static ArtJob     s_jobs[ART_JOBS];
static uint64_t   s_frame;
static int        s_pending;

// Keys whose image could not be fetched or decoded. Without this, every frame
// re-queued the same dead favicon and kept all three task workers busy, which
// starved the online catalogue requests and made the Online tab look stuck.
#define ART_FAIL_MAX 32
static char s_failed[ART_FAIL_MAX][192];
static int  s_failed_next;

static bool failed_before(const char *key) {
    for (int i = 0; i < ART_FAIL_MAX; ++i)
        if (s_failed[i][0] && strcmp(s_failed[i], key) == 0) return true;
    return false;
}

static void note_failure(const char *key) {
    if (!key || !key[0]) return;
    util_copy(s_failed[s_failed_next], sizeof s_failed[0], key);
    s_failed_next = (s_failed_next + 1) % ART_FAIL_MAX;
}

static void job_reset(ArtJob *j) {
    free(j->pixels);
    memset(j, 0, sizeof *j);
}

// ---------------------------------------------------------------------------
// Worker side: load, decode, downscale
// ---------------------------------------------------------------------------
static uint8_t *load_local_art(const char *path, int *out_len) {
    VwTagInfo info;
    if (tags_read(path, &info)) {
        if (info.art_data && info.art_size > 0) {
            uint8_t *art = info.art_data;
            *out_len = (int)info.art_size;
            info.art_data = NULL;   // transfer ownership to the caller
            info.art_size = 0;
            tags_free(&info);
            return art;
        }
        tags_free(&info);
    }
    // Look for a folder image next to the track.
    char dir[VW_PATH_MAX];
    util_copy(dir, sizeof dir, path);
    char *slash = strrchr(dir, '/');
    if (slash) *slash = '\0';
    static const char *kNames[] = {"cover.jpg", "cover.png", "folder.jpg", "album.jpg",
                                   "front.jpg", "Folder.jpg", "Cover.jpg"};
    for (int i = 0; i < (int)(sizeof kNames / sizeof kNames[0]); ++i) {
        char candidate[VW_PATH_MAX];
        fs_path_join(candidate, sizeof candidate, dir, kNames[i]);
        size_t size = 0;
        char *data = fs_read_file(candidate, &size);
        if (data) {
            *out_len = (int)size;
            return (uint8_t *)data;
        }
    }
    *out_len = 0;
    return NULL;
}

// Simple box filter so a 1400x1400 cover does not eat a megabyte of VRAM.
static uint8_t *downscale_rgba(const uint8_t *src, int sw, int sh, int *ow, int *oh) {
    int max = sw > sh ? sw : sh;
    if (max <= ART_MAX_DIM) {
        *ow = sw;
        *oh = sh;
        uint8_t *copy = (uint8_t *)malloc((size_t)sw * (size_t)sh * 4);
        if (!copy) return NULL;
        memcpy(copy, src, (size_t)sw * (size_t)sh * 4);
        return copy;
    }
    float scale = (float)ART_MAX_DIM / (float)max;
    int dw = (int)(sw * scale);
    int dh = (int)(sh * scale);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    uint8_t *dst = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4);
    if (!dst) return NULL;
    int bx = sw / dw;
    int by = sh / dh;
    if (bx < 1) bx = 1;
    if (by < 1) by = 1;
    for (int y = 0; y < dh; ++y) {
        for (int x = 0; x < dw; ++x) {
            int r = 0, g = 0, b = 0, a = 0, n = 0;
            int sy0 = y * by;
            int sx0 = x * bx;
            for (int yy = 0; yy < by; ++yy) {
                int sy = sy0 + yy;
                if (sy >= sh) break;
                const uint8_t *row = src + ((size_t)sy * sw + sx0) * 4;
                for (int xx = 0; xx < bx; ++xx) {
                    if (sx0 + xx >= sw) break;
                    r += row[xx * 4 + 0];
                    g += row[xx * 4 + 1];
                    b += row[xx * 4 + 2];
                    a += row[xx * 4 + 3];
                    n++;
                }
            }
            if (!n) n = 1;
            uint8_t *o = dst + ((size_t)y * dw + x) * 4;
            o[0] = (uint8_t)(r / n);
            o[1] = (uint8_t)(g / n);
            o[2] = (uint8_t)(b / n);
            o[3] = (uint8_t)(a / n);
        }
    }
    *ow = dw;
    *oh = dh;
    return dst;
}

static void artwork_job(void *ctx) {
    ArtJob *j = (ArtJob *)ctx;
    uint8_t *data = NULL;
    int len = 0;
    if (util_starts_with(j->source, "http://") || util_starts_with(j->source, "https://")) {
        size_t got = 0;
        char err[96] = "";
        data = (uint8_t *)http_get(j->source, &got, err, sizeof err);
        len = (int)got;
        if (!data) {
            LOGW("artwork: %s failed (%s)", j->source, err);
            return;
        }
        // Three of these decode at once on a 96 MB heap; a runaway cover would
        // spend most of it before the downscale ever runs.
        if (len > 3 * 1024 * 1024) {
            LOGW("artwork: %s is %d bytes, skipped", j->source, len);
            free(data);
            return;
        }
    } else {
        data = load_local_art(j->source, &len);
        if (!data) return;
    }
    if (len <= 0) {
        free(data);
        return;
    }
    int iw = 0, ih = 0, ic = 0;
    if (stbi_info_from_memory(data, len, &iw, &ih, &ic) && (iw > 4096 || ih > 4096)) {
        LOGW("artwork: %dx%d image skipped", iw, ih);
        free(data);
        return;
    }
    int w = 0, h = 0, comp = 0;
    uint8_t *rgba = stbi_load_from_memory(data, len, &w, &h, &comp, 4);
    free(data);
    if (!rgba || w <= 0 || h <= 0) {
        if (rgba) stbi_image_free(rgba);
        return;
    }
    int ow = 0, oh = 0;
    uint8_t *scaled = downscale_rgba(rgba, w, h, &ow, &oh);
    stbi_image_free(rgba);
    if (!scaled) return;
    j->pixels = scaled;
    j->w = ow;
    j->h = oh;
}

// ---------------------------------------------------------------------------
// UI thread
// ---------------------------------------------------------------------------
static VwArt *cache_find(const char *key) {
    for (int i = 0; i < ART_CACHE_MAX; ++i) {
        if (s_cache[i].used && strcmp(s_cache[i].key, key) == 0) return &s_cache[i];
    }
    return NULL;
}

static VwArt *cache_slot(void) {
    for (int i = 0; i < ART_CACHE_MAX; ++i)
        if (!s_cache[i].used) return &s_cache[i];
    // Evict the least recently used entry that was not touched this frame.
    VwArt *victim = NULL;
    for (int i = 0; i < ART_CACHE_MAX; ++i) {
        if (s_cache[i].last_used == s_frame) continue;
        if (!victim || s_cache[i].last_used < victim->last_used) victim = &s_cache[i];
    }
    if (!victim) victim = &s_cache[0];
    if (victim->tex) {
        // The frame that used it may still be in flight on the GPU; freeing a
        // texture it is sampling is a driver fault, not a leak.
        vita2d_wait_rendering_done();
        vita2d_free_texture(victim->tex);
        victim->tex = NULL;
    }
    memset(victim, 0, sizeof *victim);
    return victim;
}

static bool job_running_for(const char *key) {
    for (int i = 0; i < ART_JOBS; ++i)
        if (s_jobs[i].active && !s_jobs[i].finished && strcmp(s_jobs[i].key, key) == 0)
            return true;
    return false;
}

static void start_job(const char *key, const char *source) {
    for (int i = 0; i < ART_JOBS; ++i) {
        ArtJob *j = &s_jobs[i];
        if (j->active) continue;
        memset(j, 0, sizeof *j);
        j->active = true;
        util_copy(j->key, sizeof j->key, key);
        util_copy(j->source, sizeof j->source, source);
        j->task = task_submit(j, artwork_job, NULL, "vw-art");
        if (!j->task) {
            j->active = false;
            continue;
        }
        s_pending++;
        return;
    }
}

void artwork_init(void) {
    memset(s_cache, 0, sizeof s_cache);
    memset(s_jobs, 0, sizeof s_jobs);
    memset(s_failed, 0, sizeof s_failed);
    s_failed_next = 0;
    s_frame = 1;
    s_pending = 0;
}

void artwork_shutdown(void) {
    vita2d_wait_rendering_done();
    for (int i = 0; i < ART_CACHE_MAX; ++i) {
        if (s_cache[i].tex) vita2d_free_texture(s_cache[i].tex);
        s_cache[i].tex = NULL;
        s_cache[i].used = false;
    }
    // Jobs still running are left to finish; their results are freed on the
    // next tick, so shutting down mid-download is safe as long as the app quits
    // through the normal path (artwork_tick runs until the last frame).
    for (int i = 0; i < ART_JOBS; ++i) {
        if (s_jobs[i].task && task_poll(s_jobs[i].task)) {
            task_release(s_jobs[i].task);
            s_jobs[i].task = NULL;
            s_jobs[i].finished = true;
        }
        if (s_jobs[i].active && s_jobs[i].finished) job_reset(&s_jobs[i]);
    }
}

void artwork_tick(void) {
    s_frame++;
    for (int i = 0; i < ART_JOBS; ++i) {
        ArtJob *j = &s_jobs[i];
        if (j->active && j->task && task_poll(j->task)) {
            task_release(j->task);
            j->task = NULL;
            j->finished = true;
        }
        if (!j->active || !j->finished) continue;
        if (j->pixels && j->w > 0 && j->h > 0) {
            VwArt *slot = cache_find(j->key);
            if (!slot) slot = cache_slot();
            if (slot) {
                vita2d_texture *tex = vita2d_create_empty_texture(j->w, j->h);
                if (tex) {
                    unsigned int stride = vita2d_texture_get_stride(tex);
                    uint8_t *dst = (uint8_t *)vita2d_texture_get_datap(tex);
                    for (int y = 0; y < j->h; ++y)
                        memcpy(dst + (size_t)y * stride, j->pixels + (size_t)y * j->w * 4,
                               (size_t)j->w * 4);
                    util_copy(slot->key, sizeof slot->key, j->key);
                    slot->used = true;
                    slot->has_tex = true;
                    slot->tex = tex;
                    slot->last_used = s_frame;
                } else {
                    LOGE("artwork: texture allocation failed (%dx%d)", j->w, j->h);
                    note_failure(j->key);
                }
            }
        } else {
            // Download failed, decoded to nothing, or the image was rejected.
            note_failure(j->key);
        }
        job_reset(j);
        if (s_pending > 0) s_pending--;
    }
}

int artwork_pending(void) { return s_pending; }

VwArt *artwork_request(const char *key, const char *source) {
    if (!key || !key[0]) return NULL;
    VwArt *slot = cache_find(key);
    if (slot) {
        slot->last_used = s_frame;
        return slot;
    }
    if (source && source[0] && !job_running_for(key) && !failed_before(key)) start_job(key, source);
    return NULL;
}

void artwork_prefetch(const char *key, const char *source) {
    if (!key || !key[0]) return;
    if (cache_find(key) || job_running_for(key) || failed_before(key)) return;
    if (source && source[0]) start_job(key, source);
}

bool artwork_ready(const VwArt *art) { return art && art->used && art->has_tex && art->tex; }

void artwork_draw(VwArt *art, float x, float y, float w, float h) {
    if (!artwork_ready(art)) return;
    vw_texture_cover(art->tex, x, y, w, h);
}

void artwork_draw_dim(VwArt *art, float x, float y, float w, float h, float dim) {
    if (!artwork_ready(art)) return;
    vw_texture_cover_tint(art->tex, x, y, w, h, 0xFFFFFFFF, dim);
}

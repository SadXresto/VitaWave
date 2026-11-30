#include "core/util.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(VITA)
#include <psp2/kernel/processmgr.h>
#endif

uint64_t util_now_ms(void) {
#if defined(VITA)
    return (uint64_t)(sceKernelGetProcessTimeWide() / 1000ULL);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000);
#endif
}

double util_now_sec(void) { return (double)util_now_ms() / 1000.0; }

int util_clampi(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

float util_clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

float util_lerp(float a, float b, float t) { return a + (b - a) * t; }

float util_approach(float cur, float target, float speed, float dt) {
    float d = target - cur;
    float step = speed * dt;
    if (fabsf(d) <= step) return target;
    return cur + (d > 0.f ? step : -step);
}

float util_ease_out_cubic(float t) {
    t = util_clampf(t, 0.f, 1.f);
    float f = 1.f - t;
    return 1.f - f * f * f;
}

float util_ease_in_out_cubic(float t) {
    t = util_clampf(t, 0.f, 1.f);
    if (t < 0.5f) return 4.f * t * t * t;
    float f = -2.f * t + 2.f;
    return 1.f - (f * f * f) * 0.5f;
}

float util_ease_out_quad(float t) {
    t = util_clampf(t, 0.f, 1.f);
    return 1.f - (1.f - t) * (1.f - t);
}

float util_ease_out_back(float t) {
    t = util_clampf(t, 0.f, 1.f);
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.f;
    float f = t - 1.f;
    return 1.f + c3 * f * f * f + c1 * f * f;
}

static uint32_t s_rand_state = 0x9E3779B9u;

uint32_t util_rand_u32(void) {
    // xorshift32: plenty for UI/shuffle use, no libc state dependency.
    uint32_t x = s_rand_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rand_state = x ? x : 0x1234567u;
    return s_rand_state;
}

void util_rand_seed(uint32_t seed) { s_rand_state = seed ? seed : 0x9E3779B9u; }

int util_rand_range(int lo, int hi_inclusive) {
    if (hi_inclusive <= lo) return lo;
    uint32_t span = (uint32_t)(hi_inclusive - lo + 1);
    return lo + (int)(util_rand_u32() % span);
}

void util_shuffle_ints(int *arr, int n) {
    for (int i = n - 1; i > 0; --i) {
        int j = util_rand_range(0, i);
        int t = arr[i];
        arr[i] = arr[j];
        arr[j] = t;
    }
}

void util_format_time(char *out, size_t n, int total_seconds) {
    if (total_seconds < 0) total_seconds = 0;
    int h = total_seconds / 3600;
    int m = (total_seconds / 60) % 60;
    int s = total_seconds % 60;
    if (h > 0)
        snprintf(out, n, "%d:%02d:%02d", h, m, s);
    else
        snprintf(out, n, "%d:%02d", m, s);
}

void util_format_bytes(char *out, size_t n, uint64_t bytes) {
    if (bytes < 1024ULL)
        snprintf(out, n, "%llu B", (unsigned long long)bytes);
    else if (bytes < 1024ULL * 1024ULL)
        snprintf(out, n, "%.0f KB", (double)bytes / 1024.0);
    else if (bytes < 1024ULL * 1024ULL * 1024ULL)
        snprintf(out, n, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
    else
        snprintf(out, n, "%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
}

int util_parse_time(const char *s) {
    if (!s || !*s) return -1;
    int parts[3] = {0, 0, 0};
    int count = 0;
    const char *p = s;
    while (*p && count < 3) {
        if (!isdigit((unsigned char)*p)) return -1;
        int v = 0;
        while (isdigit((unsigned char)*p)) {
            v = v * 10 + (*p - '0');
            p++;
        }
        parts[count++] = v;
        if (*p == ':')
            p++;
        else
            break;
    }
    if (count == 1) return parts[0];
    if (count == 2) return parts[0] * 60 + parts[1];
    if (count == 3) return parts[0] * 3600 + parts[1] * 60 + parts[2];
    return -1;
}

size_t util_utf8_decode(const char *s, uint32_t *cp) {
    const unsigned char *u = (const unsigned char *)s;
    if (!u[0]) {
        *cp = 0;
        return 0;
    }
    if (u[0] < 0x80) {
        *cp = u[0];
        return 1;
    }
    if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) {
        *cp = ((uint32_t)(u[0] & 0x1F) << 6) | (uint32_t)(u[1] & 0x3F);
        return 2;
    }
    if ((u[0] & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) {
        *cp = ((uint32_t)(u[0] & 0x0F) << 12) | ((uint32_t)(u[1] & 0x3F) << 6) |
              (uint32_t)(u[2] & 0x3F);
        return 3;
    }
    if ((u[0] & 0xF8) == 0xF0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80 &&
        (u[3] & 0xC0) == 0x80) {
        *cp = ((uint32_t)(u[0] & 0x07) << 18) | ((uint32_t)(u[1] & 0x3F) << 12) |
              ((uint32_t)(u[2] & 0x3F) << 6) | (uint32_t)(u[3] & 0x3F);
        return 4;
    }
    *cp = '?';
    return 1;
}

int util_utf8_encode(uint32_t cp, char *out) {
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

size_t util_utf8_strlen(const char *s) {
    size_t n = 0;
    uint32_t cp;
    while (*s) {
        s += util_utf8_decode(s, &cp);
        n++;
    }
    return n;
}

void util_utf8_truncate(char *s, size_t max_bytes) {
    size_t len = strlen(s);
    if (len <= max_bytes) return;
    len = max_bytes;
    // Walk back off continuation bytes.
    while (len > 0 && ((unsigned char)s[len] & 0xC0) == 0x80) len--;
    s[len] = '\0';
}

const char *util_basename(const char *path) {
    if (!path) return "";
    const char *a = strrchr(path, '/');
    const char *b = strrchr(path, '\\');
    const char *p = a > b ? a : b;
    return p ? p + 1 : path;
}

const char *util_extension(const char *path) {
    const char *base = util_basename(path);
    const char *dot = strrchr(base, '.');
    if (!dot || dot == base) return "";
    return dot + 1;
}

void util_strip_extension(char *name) {
    char *dot = strrchr(name, '.');
    if (dot && dot != name) *dot = '\0';
}

bool util_ext_ieq(const char *ext, const char *want) {
    if (!ext || !want) return false;
    while (*ext && *want) {
        if (tolower((unsigned char)*ext) != tolower((unsigned char)*want)) return false;
        ext++;
        want++;
    }
    return *ext == '\0' && *want == '\0';
}

bool util_starts_with(const char *s, const char *prefix) {
    if (!s || !prefix) return false;
    size_t n = strlen(prefix);
    return strncmp(s, prefix, n) == 0;
}

bool util_ends_with_ci(const char *s, const char *suffix) {
    if (!s || !suffix) return false;
    size_t ls = strlen(s), lf = strlen(suffix);
    if (lf > ls) return false;
    const char *p = s + (ls - lf);
    for (size_t i = 0; i < lf; ++i)
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)suffix[i])) return false;
    return true;
}

void util_trim(char *s) {
    if (!s) return;
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
}

void util_copy(char *dst, size_t n, const char *src) {
    if (!dst || n == 0) return;
    if (!src) src = "";
    size_t len = strlen(src);
    if (len >= n) {
        len = n - 1;
        // Do not cut in the middle of a UTF-8 sequence.
        while (len > 0 && ((unsigned char)src[len] & 0xC0) == 0x80) len--;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

bool util_path_is_music(const char *path) {
    const char *e = util_extension(path);
    return util_ext_ieq(e, "mp3") || util_ext_ieq(e, "mp2") || util_ext_ieq(e, "mpga") ||
           util_ext_ieq(e, "flac") || util_ext_ieq(e, "wav") || util_ext_ieq(e, "wave") ||
           util_ext_ieq(e, "ogg") || util_ext_ieq(e, "oga") || util_ext_ieq(e, "aif") ||
           util_ext_ieq(e, "aiff");
}

void util_safe_utf8(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    size_t o = 0;
    const unsigned char *p = (const unsigned char *)(src ? src : "");
    while (*p && o + 4 < cap) {
        unsigned char c = *p;
        int extra;
        unsigned int cp;
        if (c < 0x80) {
            extra = 0;
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            extra = 1;
            cp = c & 0x1Fu;
        } else if ((c & 0xF0) == 0xE0) {
            extra = 2;
            cp = c & 0x0Fu;
        } else if ((c & 0xF8) == 0xF0) {
            extra = 3;
            cp = c & 0x07u;
        } else {
            dst[o++] = '?';
            ++p;
            continue;
        }

        bool valid = true;
        for (int i = 1; i <= extra; ++i) {
            if ((p[i] & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (p[i] & 0x3Fu);
        }
        if (!valid || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            dst[o++] = '?';
            ++p;
            continue;
        }
        if (cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F)) {
            p += extra + 1;   // drop control characters entirely
            continue;
        }
        for (int i = 0; i <= extra; ++i) dst[o++] = (char)p[i];
        p += extra + 1;
    }
    dst[o] = '\0';
    util_trim(dst);
}

void util_title_from_filename(const char *path, char *out, size_t n) {
    char base[256];
    util_copy(base, sizeof base, util_basename(path));
    util_strip_extension(base);
    // Replace underscores with spaces, collapse " - " separators untouched.
    for (char *p = base; *p; ++p)
        if (*p == '_') *p = ' ';
    util_trim(base);
    util_copy(out, n, base);
}

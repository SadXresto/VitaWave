// VitaWave - small platform-independent helpers
#ifndef VW_UTIL_H
#define VW_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

uint64_t util_now_ms(void);
double   util_now_sec(void);

int   util_clampi(int v, int lo, int hi);
float util_clampf(float v, float lo, float hi);
float util_lerp(float a, float b, float t);
// Frame-rate independent approach of `cur` towards `target`.
float util_approach(float cur, float target, float speed, float dt);
float util_ease_out_cubic(float t);
float util_ease_in_out_cubic(float t);
float util_ease_out_quad(float t);
float util_ease_out_back(float t);

uint32_t util_rand_u32(void);
void     util_rand_seed(uint32_t seed);
int      util_rand_range(int lo, int hi_inclusive);
void     util_shuffle_ints(int *arr, int n);

void util_format_time(char *out, size_t n, int total_seconds);
void util_format_bytes(char *out, size_t n, uint64_t bytes);
int  util_parse_time(const char *s);   // "12:34" -> 754, "1:02:03" -> 3723, else -1

// UTF-8. util_utf8_decode returns the number of bytes consumed (0 at terminator).
size_t util_utf8_decode(const char *s, uint32_t *cp);
int    util_utf8_encode(uint32_t cp, char *out);
size_t util_utf8_strlen(const char *s);
// Cuts a UTF-8 string so it fits in max_bytes, never splitting a sequence.
void util_utf8_truncate(char *s, size_t max_bytes);

const char *util_basename(const char *path);
const char *util_extension(const char *path);   // "mp3" style, "" when absent
void util_strip_extension(char *name);
bool util_ext_ieq(const char *ext, const char *want);
bool util_starts_with(const char *s, const char *prefix);
bool util_ends_with_ci(const char *s, const char *suffix);
void util_trim(char *s);
void util_copy(char *dst, size_t n, const char *src);
bool util_path_is_music(const char *path);

// Copies `src` into `dst` as valid UTF-8, replacing control characters and
// broken sequences. Tags, station names and ICY titles are arbitrary bytes.
void util_safe_utf8(char *dst, size_t cap, const char *src);

// Human friendly "Artist - Title" fallback from a file name.
void util_title_from_filename(const char *path, char *out, size_t n);

#endif

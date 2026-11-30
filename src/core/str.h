// VitaWave - dynamic strings and text helpers
#ifndef VW_STR_H
#define VW_STR_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} StrBuf;

void  sb_init(StrBuf *sb);
void  sb_free(StrBuf *sb);
void  sb_clear(StrBuf *sb);
void  sb_reserve(StrBuf *sb, size_t extra);
void  sb_append(StrBuf *sb, const char *s);
void  sb_appendn(StrBuf *sb, const char *s, size_t n);
void  sb_appendf(StrBuf *sb, const char *fmt, ...);
void  sb_appendc(StrBuf *sb, char c);
char *sb_steal(StrBuf *sb);          // caller frees; sb is reset to empty
const char *sb_cstr(StrBuf *sb);

char *str_dup(const char *s);
char *str_ndup(const char *s, size_t n);
bool  str_icontains(const char *haystack, const char *needle);
bool  str_iequals(const char *a, const char *b);
int   str_casecmp(const char *a, const char *b);
void  str_url_encode(StrBuf *out, const char *s);
void  str_url_decode(char *s);
void  str_html_unescape(char *s);
// Length of the longest prefix of `s` that fits `max_px`, using a measure fn.
typedef int (*StrMeasureFn)(void *ctx, const char *s, int len);
int   str_fit_prefix(void *ctx, StrMeasureFn measure, const char *s, int max_px);

#endif

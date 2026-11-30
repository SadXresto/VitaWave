#include "core/str.h"

#include "core/util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool sb_grow(StrBuf *sb, size_t extra) {
    if (sb->len + extra + 1 <= sb->cap) return true;
    size_t cap = sb->cap ? sb->cap : 128;
    while (cap < sb->len + extra + 1) cap *= 2;
    char *p = (char *)realloc(sb->data, cap);
    if (!p) return false;
    sb->data = p;
    sb->cap = cap;
    return true;
}

void sb_init(StrBuf *sb) {
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

void sb_free(StrBuf *sb) {
    free(sb->data);
    sb_init(sb);
}

void sb_clear(StrBuf *sb) {
    sb->len = 0;
    if (sb->data) sb->data[0] = '\0';
}

void sb_reserve(StrBuf *sb, size_t extra) { sb_grow(sb, extra); }

void sb_appendn(StrBuf *sb, const char *s, size_t n) {
    if (!s || !n) return;
    if (!sb_grow(sb, n)) return;
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

void sb_append(StrBuf *sb, const char *s) {
    if (s) sb_appendn(sb, s, strlen(s));
}

void sb_appendc(StrBuf *sb, char c) { sb_appendn(sb, &c, 1); }

void sb_appendf(StrBuf *sb, const char *fmt, ...) {
    char stackbuf[512];
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(stackbuf, sizeof stackbuf, fmt, ap);
    va_end(ap);
    if (n < 0) {
        va_end(ap2);
        return;
    }
    if ((size_t)n < sizeof stackbuf) {
        sb_appendn(sb, stackbuf, (size_t)n);
    } else {
        char *heap = (char *)malloc((size_t)n + 1);
        if (heap) {
            vsnprintf(heap, (size_t)n + 1, fmt, ap2);
            sb_appendn(sb, heap, (size_t)n);
            free(heap);
        }
    }
    va_end(ap2);
}

char *sb_steal(StrBuf *sb) {
    char *p = sb->data;
    if (!p) p = str_dup("");
    sb_init(sb);
    return p;
}

const char *sb_cstr(StrBuf *sb) { return sb->data ? sb->data : ""; }

char *str_dup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

char *str_ndup(const char *s, size_t n) {
    if (!s) return NULL;
    char *p = (char *)malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static int lower(int c) { return tolower((unsigned char)c); }

bool str_icontains(const char *haystack, const char *needle) {
    if (!haystack || !needle) return false;
    if (!*needle) return true;
    size_t nl = strlen(needle);
    for (const char *p = haystack; *p; ++p) {
        size_t i = 0;
        while (i < nl && p[i] && lower(p[i]) == lower(needle[i])) i++;
        if (i == nl) return true;
    }
    return false;
}

bool str_iequals(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *b) {
        if (lower(*a) != lower(*b)) return false;
        a++;
        b++;
    }
    return *a == *b;
}

int str_casecmp(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *b) {
        int d = lower(*a) - lower(*b);
        if (d) return d;
        a++;
        b++;
    }
    return lower(*a) - lower(*b);
}

void str_url_encode(StrBuf *out, const char *s) {
    static const char *hex = "0123456789ABCDEF";
    if (!s) return;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            sb_appendc(out, (char)c);
        } else {
            sb_appendc(out, '%');
            sb_appendc(out, hex[c >> 4]);
            sb_appendc(out, hex[c & 0xF]);
        }
    }
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void str_url_decode(char *s) {
    if (!s) return;
    char *w = s;
    for (char *r = s; *r; ++r) {
        if (*r == '%' && hexval(r[1]) >= 0 && hexval(r[2]) >= 0) {
            *w++ = (char)((hexval(r[1]) << 4) | hexval(r[2]));
            r += 2;
        } else if (*r == '+') {
            *w++ = ' ';
        } else {
            *w++ = *r;
        }
    }
    *w = '\0';
}

void str_html_unescape(char *s) {
    if (!s) return;
    static const struct {
        const char *ent;
        char        ch;
    } ents[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'},
        {"&#39;", '\''}, {"&apos;", '\''}, {"&nbsp;", ' '},
    };
    char *w = s;
    for (char *r = s; *r;) {
        bool replaced = false;
        if (*r == '&') {
            for (size_t i = 0; i < sizeof ents / sizeof ents[0]; ++i) {
                size_t n = strlen(ents[i].ent);
                if (strncmp(r, ents[i].ent, n) == 0) {
                    *w++ = ents[i].ch;
                    r += n;
                    replaced = true;
                    break;
                }
            }
            // Numeric entities: &#123;
            if (!replaced && r[1] == '#') {
                char *end = NULL;
                long v = strtol(r + 2, &end, 10);
                if (end && *end == ';' && v > 0 && v < 0x110000) {
                    char tmp[4];
                    int n = util_utf8_encode((unsigned)v, tmp);
                    for (int i = 0; i < n; ++i) *w++ = tmp[i];
                    r = end + 1;
                    replaced = true;
                }
            }
        }
        if (!replaced) *w++ = *r++;
    }
    *w = '\0';
}

int str_fit_prefix(void *ctx, StrMeasureFn measure, const char *s, int max_px) {
    if (!s || max_px <= 0) return 0;
    int len = (int)strlen(s);
    if (measure(ctx, s, len) <= max_px) return len;
    // Glyph advance widths only grow with the prefix, so the first prefix that
    // does not fit ends the search. Only UTF-8 code point boundaries count.
    int best = 0;
    for (int i = 1; i <= len; ++i) {
        if (((unsigned char)s[i] & 0xC0) == 0x80) continue;
        if (measure(ctx, s, i) <= max_px)
            best = i;
        else
            break;
    }
    return best;
}

#include "library/tags.h"

#include "core/log.h"
#include "core/util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t syncsafe32(const unsigned char *p) {
    return ((uint32_t)(p[0] & 0x7F) << 21) | ((uint32_t)(p[1] & 0x7F) << 14) |
           ((uint32_t)(p[2] & 0x7F) << 7) | (uint32_t)(p[3] & 0x7F);
}

static void copy_clean(char *dst, size_t n, const char *src) {
    util_copy(dst, n, src);
    util_trim(dst);
}

// Latin-1 (or ASCII) to UTF-8.
static void latin1_to_utf8(char *dst, size_t cap, const unsigned char *src, size_t len) {
    size_t o = 0;
    for (size_t i = 0; i < len && src[i]; ++i) {
        unsigned char c = src[i];
        if (c < 0x80) {
            if (o + 1 >= cap) break;
            dst[o++] = (char)c;
        } else {
            if (o + 2 >= cap) break;
            dst[o++] = (char)(0xC0 | (c >> 6));
            dst[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    dst[o] = '\0';
}

static void utf16_to_utf8(char *dst, size_t cap, const unsigned char *src, size_t len,
                          bool big_endian) {
    size_t o = 0;
    size_t i = 0;
    if (len >= 2) {
        if (src[0] == 0xFF && src[1] == 0xFE) {
            big_endian = false;
            i = 2;
        } else if (src[0] == 0xFE && src[1] == 0xFF) {
            big_endian = true;
            i = 2;
        }
    }
    while (i + 1 < len) {
        uint32_t u = big_endian ? ((uint32_t)src[i] << 8 | src[i + 1])
                                : ((uint32_t)src[i + 1] << 8 | src[i]);
        i += 2;
        if (u == 0) break;
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < len) {
            uint32_t lo = big_endian ? ((uint32_t)src[i] << 8 | src[i + 1])
                                     : ((uint32_t)src[i + 1] << 8 | src[i]);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                i += 2;
            }
        }
        char tmp[4];
        int n = util_utf8_encode(u, tmp);
        if (o + (size_t)n >= cap) break;
        for (int k = 0; k < n; ++k) dst[o++] = tmp[k];
    }
    dst[o] = '\0';
}

static void decode_text(char *dst, size_t cap, const unsigned char *data, size_t len) {
    if (len == 0) {
        dst[0] = '\0';
        return;
    }
    unsigned char enc = data[0];
    const unsigned char *p = data + 1;
    size_t n = len - 1;
    // Strip a terminating NUL for single byte encodings.
    while (n > 0 && p[n - 1] == 0) n--;
    switch (enc) {
        case 1:
            utf16_to_utf8(dst, cap, p, n, false);
            break;
        case 2:
            utf16_to_utf8(dst, cap, p, n, true);
            break;
        case 3:
            util_copy(dst, cap, (const char *)p);
            break;
        default:
            latin1_to_utf8(dst, cap, p, n);
            break;
    }
    util_trim(dst);
}

static int parse_track_number(const char *s) {
    while (*s && !isdigit((unsigned char)*s)) s++;
    return atoi(s);
}

static int parse_year(const char *s) {
    while (*s && !isdigit((unsigned char)*s)) s++;
    int y = atoi(s);
    return (y > 1000 && y < 3000) ? y : 0;
}

// ---------------------------------------------------------------------------
// ID3v2
// ---------------------------------------------------------------------------
static void id3_handle_frame(VwTagInfo *out, const char *id, const unsigned char *data,
                             size_t len) {
    if (len < 1) return;
    if (strcmp(id, "TIT2") == 0 || strcmp(id, "TT2") == 0) {
        decode_text(out->title, sizeof out->title, data, len);
    } else if (strcmp(id, "TPE1") == 0 || strcmp(id, "TP1") == 0) {
        decode_text(out->artist, sizeof out->artist, data, len);
    } else if (strcmp(id, "TALB") == 0 || strcmp(id, "TAL") == 0) {
        decode_text(out->album, sizeof out->album, data, len);
    } else if (strcmp(id, "TCON") == 0 || strcmp(id, "TCO") == 0) {
        char tmp[96];
        decode_text(tmp, sizeof tmp, data, len);
        // "(17)Rock" style genre strings: keep the readable part.
        char *paren = strchr(tmp, ')');
        if (paren && tmp[0] == '(') util_copy(out->genre, sizeof out->genre, paren + 1);
        else util_copy(out->genre, sizeof out->genre, tmp);
        util_trim(out->genre);
    } else if (strcmp(id, "TRCK") == 0 || strcmp(id, "TRK") == 0) {
        char tmp[32];
        decode_text(tmp, sizeof tmp, data, len);
        out->track_no = parse_track_number(tmp);
    } else if (strcmp(id, "TYER") == 0 || strcmp(id, "TDRC") == 0 || strcmp(id, "TYE") == 0) {
        char tmp[32];
        decode_text(tmp, sizeof tmp, data, len);
        out->year = parse_year(tmp);
    } else if ((strcmp(id, "APIC") == 0 || strcmp(id, "PIC") == 0) && !out->art_data && len > 12) {
        unsigned char enc = data[0];
        size_t off = 1;
        char mime[24];
        if (strcmp(id, "PIC") == 0) {
            if (len < 6) return;
            snprintf(mime, sizeof mime, "image/%s",
                     (data[1] == 'J' || data[1] == 'j') ? "jpeg" : "png");
            off = 5;  // encoding + 3 char format + type
        } else {
            size_t m = 0;
            while (off < len && data[off] && m + 1 < sizeof mime) mime[m++] = (char)data[off++];
            mime[m] = '\0';
            off++;  // NUL
            if (off < len) off++;  // picture type
        }
        // Description, terminated per the text encoding.
        if (enc == 1 || enc == 2) {
            while (off + 1 < len && !(data[off] == 0 && data[off + 1] == 0)) off += 2;
            off += 2;
        } else {
            while (off < len && data[off]) off++;
            off++;
        }
        if (off >= len) return;
        size_t art_len = len - off;
        if (art_len < 64 || art_len > 8u * 1024u * 1024u) return;
        unsigned char *art = (unsigned char *)malloc(art_len);
        if (!art) return;
        memcpy(art, data + off, art_len);
        out->art_data = art;
        out->art_size = art_len;
        util_copy(out->art_mime, sizeof out->art_mime, mime);
        if (!out->art_mime[0]) util_copy(out->art_mime, sizeof out->art_mime, "image/jpeg");
    }
}

static bool id3v2_read(FILE *f, VwTagInfo *out, bool *has_any) {
    unsigned char hdr[10];
    if (fread(hdr, 1, 10, f) != 10) return false;
    if (memcmp(hdr, "ID3", 3) != 0) {
        fseek(f, 0, SEEK_SET);
        return false;
    }
    int ver = hdr[3];
    uint32_t size = syncsafe32(hdr + 6);
    if (size < 10 || size > 32u * 1024u * 1024u) return false;

    unsigned char *tag = (unsigned char *)malloc(size);
    if (!tag) return false;
    size_t got = fread(tag, 1, size, f);
    if (got < 10) {
        free(tag);
        return false;
    }

    size_t pos = 0;
    if (ver == 2) {
        while (pos + 6 <= got) {
            char id[4] = {0};
            memcpy(id, tag + pos, 3);
            if (id[0] == 0) break;
            size_t flen = ((size_t)tag[pos + 3] << 16) | ((size_t)tag[pos + 4] << 8) |
                          tag[pos + 5];
            pos += 6;
            if (flen == 0 || pos + flen > got) break;
            id3_handle_frame(out, id, tag + pos, flen);
            *has_any = true;
            pos += flen;
        }
    } else {
        while (pos + 10 <= got) {
            char id[5] = {0};
            memcpy(id, tag + pos, 4);
            if (id[0] == 0) break;
            size_t flen = (ver >= 4) ? syncsafe32(tag + pos + 4) : be32(tag + pos + 4);
            pos += 10;
            if (flen == 0 || pos + flen > got) break;
            id3_handle_frame(out, id, tag + pos, flen);
            *has_any = true;
            pos += flen;
        }
    }
    free(tag);
    return true;
}

// ---------------------------------------------------------------------------
// ID3v1
// ---------------------------------------------------------------------------
static bool id3v1_read(FILE *f, VwTagInfo *out) {
    if (fseek(f, 0, SEEK_END) != 0) return false;
    long size = ftell(f);
    if (size < 128) return false;
    if (fseek(f, size - 128, SEEK_SET) != 0) return false;
    unsigned char tag[128];
    if (fread(tag, 1, 128, f) != 128) return false;
    if (memcmp(tag, "TAG", 3) != 0) return false;

    char tmp[64];
    if (!out->title[0]) {
        latin1_to_utf8(tmp, sizeof tmp, tag + 3, 30);
        copy_clean(out->title, sizeof out->title, tmp);
    }
    if (!out->artist[0]) {
        latin1_to_utf8(tmp, sizeof tmp, tag + 33, 30);
        copy_clean(out->artist, sizeof out->artist, tmp);
    }
    if (!out->album[0]) {
        latin1_to_utf8(tmp, sizeof tmp, tag + 63, 30);
        copy_clean(out->album, sizeof out->album, tmp);
    }
    if (!out->year) {
        latin1_to_utf8(tmp, sizeof tmp, tag + 93, 4);
        out->year = parse_year(tmp);
    }
    if (tag[125] == 0 && tag[126] != 0 && out->track_no == 0) out->track_no = tag[126];
    return true;
}

// ---------------------------------------------------------------------------
// FLAC (STREAMINFO, VORBIS_COMMENT, PICTURE)
// ---------------------------------------------------------------------------
static void vorbis_comment_apply(VwTagInfo *out, const char *comment, size_t len) {
    const char *eq = (const char *)memchr(comment, '=', len);
    if (!eq) return;
    size_t klen = (size_t)(eq - comment);
    const char *val = eq + 1;
    size_t vlen = len - klen - 1;
    char value[256];
    size_t vc = vlen < sizeof value - 1 ? vlen : sizeof value - 1;
    latin1_to_utf8(value, sizeof value, (const unsigned char *)val, vc);
    util_trim(value);

#define VC_IS(name) (klen == sizeof(name) - 1 && strncasecmp(comment, name, klen) == 0)
    if (VC_IS("TITLE")) {
        if (!out->title[0]) copy_clean(out->title, sizeof out->title, value);
    } else if (VC_IS("ARTIST")) {
        if (!out->artist[0]) copy_clean(out->artist, sizeof out->artist, value);
    } else if (VC_IS("ALBUMARTIST")) {
        if (!out->artist[0]) copy_clean(out->artist, sizeof out->artist, value);
    } else if (VC_IS("ALBUM")) {
        if (!out->album[0]) copy_clean(out->album, sizeof out->album, value);
    } else if (VC_IS("GENRE")) {
        copy_clean(out->genre, sizeof out->genre, value);
    } else if (VC_IS("TRACKNUMBER")) {
        out->track_no = parse_track_number(value);
    } else if (VC_IS("DATE") || VC_IS("YEAR")) {
        if (!out->year) out->year = parse_year(value);
    }
#undef VC_IS
}

static bool flac_read(FILE *f, VwTagInfo *out) {
    unsigned char hdr[4];
    if (fseek(f, 0, SEEK_SET) != 0) return false;
    if (fread(hdr, 1, 4, f) != 4 || memcmp(hdr, "fLaC", 4) != 0) return false;

    bool last = false;
    while (!last) {
        unsigned char bh[4];
        if (fread(bh, 1, 4, f) != 4) break;
        last = (bh[0] & 0x80) != 0;
        int type = bh[0] & 0x7F;
        uint32_t len = ((uint32_t)bh[1] << 16) | ((uint32_t)bh[2] << 8) | bh[3];

        if (type == 0 && len == 34) {
            unsigned char si[34];
            if (fread(si, 1, 34, f) != 34) break;
            uint32_t rate = ((uint32_t)si[10] << 12) | ((uint32_t)si[11] << 4) |
                            ((uint32_t)si[12] >> 4);
            uint64_t total = ((uint64_t)(si[13] & 0x0F) << 32) | ((uint64_t)si[14] << 24) |
                             ((uint64_t)si[15] << 16) | ((uint64_t)si[16] << 8) | si[17];
            if (rate > 0 && total > 0) out->duration_ms = (int)(total * 1000 / rate);
        } else if (type == 4 && len > 8 && len < 1024u * 1024u) {
            unsigned char *buf = (unsigned char *)malloc(len);
            if (!buf) break;
            if (fread(buf, 1, len, f) != len) {
                free(buf);
                break;
            }
            uint32_t vlen = le32(buf);
            size_t pos = 4 + vlen;
            while (pos + 4 <= len) {
                uint32_t clen = le32(buf + pos);
                pos += 4;
                if (pos + clen > len) break;
                if (clen < 512) vorbis_comment_apply(out, (const char *)buf + pos, clen);
                pos += clen;
            }
            free(buf);
        } else if (type == 6 && len > 32 && len < 16u * 1024u * 1024u && !out->art_data) {
            unsigned char *buf = (unsigned char *)malloc(len);
            if (!buf) break;
            if (fread(buf, 1, len, f) != len) {
                free(buf);
                break;
            }
            // type(4) mime_len(4) mime desc_len(4) desc w h depth colors data_len(4) data
            size_t pos = 4;
            uint32_t mime_len = le32(buf + pos);
            pos += 4;
            if (pos + mime_len + 4 <= len) {
                char mime[24];
                size_t mc = mime_len < sizeof mime - 1 ? mime_len : sizeof mime - 1;
                memcpy(mime, buf + pos, mc);
                mime[mc] = '\0';
                pos += mime_len;
                uint32_t desc_len = le32(buf + pos);
                pos += 4 + desc_len + 16;
                if (pos + 4 <= len) {
                    uint32_t dlen = le32(buf + pos);
                    pos += 4;
                    if (pos + dlen <= len && dlen > 64) {
                        unsigned char *art = (unsigned char *)malloc(dlen);
                        if (art) {
                            memcpy(art, buf + pos, dlen);
                            out->art_data = art;
                            out->art_size = dlen;
                            util_copy(out->art_mime, sizeof out->art_mime, mime);
                        }
                    }
                }
            }
            free(buf);
        } else {
            fseek(f, (long)len, SEEK_CUR);
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// MP3 duration (Xing/VBRI header or CBR estimate)
// ---------------------------------------------------------------------------
static int mp3_duration_ms(FILE *f) {
    if (fseek(f, 0, SEEK_END) != 0) return -1;
    long file_size = ftell(f);
    if (file_size < 1024) return -1;

    // Skip an ID3v2 tag if present.
    long start = 0;
    unsigned char id3[10];
    fseek(f, 0, SEEK_SET);
    if (fread(id3, 1, 10, f) == 10 && memcmp(id3, "ID3", 3) == 0)
        start = 10 + (long)syncsafe32(id3 + 6);

    // Find the first frame header so the sample rate and bitrate are known.
    unsigned char buf[8192];
    fseek(f, start, SEEK_SET);
    size_t got = fread(buf, 1, sizeof buf, f);
    long audio_bytes = file_size - start;
    for (size_t i = 0; i + 4 < got; ++i) {
        if (buf[i] == 0xFF && (buf[i + 1] & 0xE0) == 0xE0) {
            int version = (buf[i + 1] >> 3) & 0x03;   // 3 = MPEG1
            int layer = (buf[i + 1] >> 1) & 0x03;     // 1 = layer III
            if (layer != 1) continue;
            static const int rates[4] = {44100, 48000, 32000, 0};
            int rate = rates[(buf[i + 2] >> 2) & 0x03];
            if (rate == 0) continue;
            if (version == 2) rate /= 2;  // MPEG2
            if (version == 0) rate /= 4;  // MPEG2.5
            static const int br_v1[16] = {0, 32, 40, 48, 56, 64, 80, 96,
                                          112, 128, 160, 192, 224, 256, 320, 0};
            static const int br_v2[16] = {0, 8, 16, 24, 32, 40, 48, 56,
                                          64, 80, 96, 112, 128, 144, 160, 0};
            int bri = (buf[i + 2] >> 4) & 0x0F;
            int bitrate = (version == 3) ? br_v1[bri] : br_v2[bri];

            // Xing/Info frame count gives the exact duration for VBR.
            for (size_t j = i + 4; j + 12 < got && j < i + 200; ++j) {
                if (memcmp(buf + j, "Xing", 4) == 0 || memcmp(buf + j, "Info", 4) == 0) {
                    uint32_t flags = be32(buf + j + 4);
                    if (flags & 0x0001) {
                        uint32_t frames = be32(buf + j + 8);
                        int spf = (version == 3) ? 1152 : 576;
                        if (frames > 0) return (int)((int64_t)frames * spf * 1000 / rate);
                    }
                }
                if (memcmp(buf + j, "VBRI", 4) == 0 && j + 18 < got) {
                    uint32_t frames = be32(buf + j + 14);
                    if (frames > 0) return (int)((int64_t)frames * 1152 * 1000 / rate);
                }
            }
            if (bitrate > 0) {
                int64_t ms = (int64_t)audio_bytes * 8 / bitrate;  // bytes*8/(kbps) = ms
                return (int)ms;
            }
            break;
        }
    }
    return -1;
}

static int wav_duration_ms(FILE *f) {
    unsigned char hdr[12];
    fseek(f, 0, SEEK_SET);
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) != 0) return -1;
    uint32_t rate = 0, byte_rate = 0, data_bytes = 0;
    unsigned char chunk[8];
    while (fread(chunk, 1, 8, f) == 8) {
        uint32_t size = le32(chunk + 4);
        if (memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char fmt[16];
            if (fread(fmt, 1, 16, f) != 16) return -1;
            rate = le32(fmt + 4);
            byte_rate = le32(fmt + 8);
            fseek(f, (long)(size - 16), SEEK_CUR);
        } else if (memcmp(chunk, "data", 4) == 0) {
            data_bytes = size;
            break;
        } else {
            if (size & 1u) size++;
            fseek(f, (long)size, SEEK_CUR);
        }
    }
    if (rate == 0 || byte_rate == 0 || data_bytes == 0) return -1;
    return (int)((int64_t)data_bytes * 1000 / byte_rate);
}

// ---------------------------------------------------------------------------
// Public entry points
// ---------------------------------------------------------------------------
bool tags_read(const char *path, VwTagInfo *out) {
    memset(out, 0, sizeof *out);
    out->duration_ms = -1;
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    unsigned char magic[4];
    size_t m = fread(magic, 1, 4, f);
    fseek(f, 0, SEEK_SET);

    bool has_v2 = false;
    if (m >= 3 && memcmp(magic, "ID3", 3) == 0) {
        id3v2_read(f, out, &has_v2);
    } else if (m == 4 && memcmp(magic, "fLaC", 4) == 0) {
        flac_read(f, out);
    } else if (m == 4 && memcmp(magic, "OggS", 4) == 0) {
        // Vorbis comments are handled by the decoder's own container parse; the
        // filename fallback covers the common case for Ogg files.
    }
    if (!out->title[0] || !out->artist[0] || !out->album[0]) id3v1_read(f, out);
    if (out->duration_ms < 0) {
        const char *ext = util_extension(path);
        if (util_ext_ieq(ext, "mp3")) {
            out->duration_ms = mp3_duration_ms(f);
        } else if (util_ext_ieq(ext, "wav")) {
            out->duration_ms = wav_duration_ms(f);
        }
    }
    fclose(f);
    return true;
}

void tags_free(VwTagInfo *info) {
    if (!info) return;
    free(info->art_data);
    info->art_data = NULL;
    info->art_size = 0;
}

int tags_duration_ms(const char *path) {
    VwTagInfo info;
    if (!tags_read(path, &info)) return -1;
    int d = info.duration_ms;
    tags_free(&info);
    return d;
}

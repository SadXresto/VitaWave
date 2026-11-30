#include "ui/font.h"

#include "ui/theme.h"

#include "core/fs.h"
#include "core/log.h"
#include "core/util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <vita2d.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#define ATLAS_W 1024
#define ATLAS_H 1024
#define ASCII_FIRST 32
#define ASCII_COUNT 95
#define LATIN_FIRST 160
#define LATIN_COUNT 96
#define EXTRA_COUNT 8
#define GLYPH_COUNT (ASCII_COUNT + LATIN_COUNT + EXTRA_COUNT)

static int kExtras[EXTRA_COUNT] = {0x2013, 0x2014, 0x2018, 0x2019,
                                         0x201C, 0x201D, 0x2022, 0x2026};

static const float kSizes[VW_TEXT_STYLE_COUNT] = {15.f, 19.f, 24.f, 32.f};

typedef struct {
    bool                ok;
    unsigned char      *ttf;
    size_t              ttf_size;
    stbtt_fontinfo      info;
    vita2d_texture     *atlas;
    stbtt_packedchar    glyphs[VW_TEXT_STYLE_COUNT][GLYPH_COUNT];
    float               scale[VW_TEXT_STYLE_COUNT];
    int                 ascent[VW_TEXT_STYLE_COUNT];
    int                 descent[VW_TEXT_STYLE_COUNT];
    int                 line_height[VW_TEXT_STYLE_COUNT];
} Face;

static Face s_faces[VW_FONT_FACE_COUNT];
// When only one face loads, the medium face is an alias of the regular one: the
// TTF buffer and atlas are shared, so shutdown must free them exactly once.
static bool s_medium_aliased;

static int glyph_index(uint32_t cp) {
    if (cp >= ASCII_FIRST && cp < ASCII_FIRST + ASCII_COUNT) return (int)(cp - ASCII_FIRST);
    if (cp >= LATIN_FIRST && cp < LATIN_FIRST + LATIN_COUNT)
        return ASCII_COUNT + (int)(cp - LATIN_FIRST);
    for (int i = 0; i < EXTRA_COUNT; ++i)
        if ((uint32_t)kExtras[i] == cp) return ASCII_COUNT + LATIN_COUNT + i;
    return -1;
}

static bool load_face(VwFontFace which, const char *path) {
    Face *f = &s_faces[which];
    // A retry after an atlas overflow re-enters here, so drop the previous TTF.
    free(f->ttf);
    memset(f, 0, sizeof *f);
    size_t len = 0;
    f->ttf = (unsigned char *)fs_read_file(path, &len);
    if (!f->ttf) {
        LOGE("font: cannot read %s", path);
        return false;
    }
    f->ttf_size = len;
    int offset = stbtt_GetFontOffsetForIndex(f->ttf, 0);
    if (offset < 0 || !stbtt_InitFont(&f->info, f->ttf, offset)) {
        LOGE("font: not a usable TTF: %s", path);
        return false;
    }

    unsigned char *bitmap = (unsigned char *)calloc(1, (size_t)ATLAS_W * ATLAS_H);
    if (!bitmap) return false;

    stbtt_pack_context pc;
    if (!stbtt_PackBegin(&pc, bitmap, ATLAS_W, ATLAS_H, ATLAS_W, 2, NULL)) {
        free(bitmap);
        LOGE("font: pack begin failed");
        return false;
    }

    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&f->info, &ascent, &descent, &gap);

    bool ok = true;
    for (int s = 0; s < VW_TEXT_STYLE_COUNT && ok; ++s) {
        float px = kSizes[s];
        stbtt_PackSetOversampling(&pc, 1, 1);
        if (!stbtt_PackFontRange(&pc, f->ttf, 0, px, ASCII_FIRST, ASCII_COUNT,
                                 &f->glyphs[s][0])) {
            ok = false;
            break;
        }
        if (!stbtt_PackFontRange(&pc, f->ttf, 0, px, LATIN_FIRST, LATIN_COUNT,
                                 &f->glyphs[s][ASCII_COUNT])) {
            ok = false;
            break;
        }
        stbtt_pack_range r;
        memset(&r, 0, sizeof r);
        r.font_size = px;
        r.array_of_unicode_codepoints = kExtras;
        r.num_chars = EXTRA_COUNT;
        r.chardata_for_range = &f->glyphs[s][ASCII_COUNT + LATIN_COUNT];
        r.h_oversample = 1;
        r.v_oversample = 1;
        if (!stbtt_PackFontRanges(&pc, f->ttf, 0, &r, 1)) {
            ok = false;
            break;
        }
        f->scale[s] = stbtt_ScaleForPixelHeight(&f->info, px);
        f->ascent[s] = (int)ceilf(ascent * f->scale[s]);
        f->descent[s] = (int)ceilf(-descent * f->scale[s]);
        f->line_height[s] = f->ascent[s] + f->descent[s];
    }
    stbtt_PackEnd(&pc);

    if (!ok) {
        LOGE("font: atlas overflow packing %s", path);
        free(bitmap);
        return false;
    }

    f->atlas = vita2d_create_empty_texture(ATLAS_W, ATLAS_H);
    if (!f->atlas) {
        LOGE("font: atlas texture allocation failed");
        free(bitmap);
        return false;
    }
    unsigned char *dst = (unsigned char *)vita2d_texture_get_datap(f->atlas);
    // GXM textures are padded: writing ATLAS_W * 4 bytes per row when the real
    // stride is larger shifts every row and shears the glyphs into nonsense.
    unsigned int stride = vita2d_texture_get_stride(f->atlas);
    // White RGB with coverage in alpha so a tint colour can recolour the glyphs.
    for (int y = 0; y < ATLAS_H; ++y) {
        const unsigned char *src_row = bitmap + (size_t)y * ATLAS_W;
        unsigned char *dst_row = dst + (size_t)y * stride;
        for (int x = 0; x < ATLAS_W; ++x) {
            dst_row[x * 4 + 0] = 255;
            dst_row[x * 4 + 1] = 255;
            dst_row[x * 4 + 2] = 255;
            dst_row[x * 4 + 3] = src_row[x];
        }
    }
    // Glyphs are drawn at their packed size, so nearest sampling is exact and
    // avoids the half-pixel blur that makes small text look smeared.
    vita2d_texture_set_filters(f->atlas, SCE_GXM_TEXTURE_FILTER_POINT,
                               SCE_GXM_TEXTURE_FILTER_POINT);
    free(bitmap);
    f->ok = true;
    LOGI("font: loaded %s (atlas 1024x1024, %dx%d)", path, ATLAS_W, ATLAS_H);
    return true;
}

bool font_init(void) {
    bool a = load_face(VW_FONT_REGULAR, "app0:/assets/fonts/Roboto-Regular.ttf");
    bool b = load_face(VW_FONT_MEDIUM, "app0:/assets/fonts/Roboto-Medium.ttf");
    if (!b && a) {
        s_faces[VW_FONT_MEDIUM] = s_faces[VW_FONT_REGULAR];
        s_medium_aliased = true;
    }
    return a || b;
}

void font_shutdown(void) {
    for (int i = 0; i < VW_FONT_FACE_COUNT; ++i) {
        Face *f = &s_faces[i];
        if (i == VW_FONT_MEDIUM && s_medium_aliased) {
            // Shared with the regular face; freeing here would double free.
            memset(f, 0, sizeof *f);
            continue;
        }
        if (f->atlas) {
            // Guard against the medium face aliasing the regular face.
            bool aliased = (i == VW_FONT_MEDIUM && f->atlas == s_faces[VW_FONT_REGULAR].atlas);
            if (!aliased) vita2d_free_texture(f->atlas);
            f->atlas = NULL;
        }
        free(f->ttf);
        f->ttf = NULL;
        f->ok = false;
    }
}

int font_line_height(VwTextStyle style) {
    const Face *f = &s_faces[VW_FONT_REGULAR];
    if (!f->ok) return (int)kSizes[style];
    return f->line_height[style];
}

int font_ascent(VwTextStyle style) {
    const Face *f = &s_faces[VW_FONT_REGULAR];
    if (!f->ok) return (int)kSizes[style];
    return f->ascent[style];
}

int font_size_px(VwTextStyle style) { return (int)kSizes[style]; }

static const stbtt_packedchar *glyph_for(const Face *f, VwTextStyle style, uint32_t cp) {
    int gi = glyph_index(cp);
    if (gi < 0) gi = (int)('?' - ASCII_FIRST);
    return &f->glyphs[style][gi];
}

static int measure_n(const Face *f, VwTextStyle style, const char *text, int byte_len) {
    if (!f || !f->ok || !text) return 0;
    int x = 0;
    uint32_t prev = 0;
    for (int i = 0; i < byte_len && text[i];) {
        uint32_t cp = 0;
        size_t adv = util_utf8_decode(text + i, &cp);
        if (!adv) break;
        const stbtt_packedchar *g = glyph_for(f, style, cp);
        if (prev)
            x += (int)(f->scale[style] *
                       stbtt_GetCodepointKernAdvance(&f->info, (int)prev, (int)cp));
        x += (int)ceilf(g->xadvance);
        prev = cp;
        i += (int)adv;
    }
    return x;
}

int text_width(VwFontFace face, VwTextStyle style, const char *text) {
    return measure_n(&s_faces[face], style, text, text ? (int)strlen(text) : 0);
}

int text_width_n(VwFontFace face, VwTextStyle style, const char *text, int byte_len) {
    return measure_n(&s_faces[face], style, text, byte_len);
}

static void draw_run(VwFontFace face, VwTextStyle style, int x, int y, uint32_t color,
                     const char *text, int byte_limit, bool use_limit) {
    const Face *f = &s_faces[face];
    if (!f->ok || !f->atlas || !text) return;
    int baseline = y + f->ascent[style];
    int pen = x;
    uint32_t prev = 0;
    for (int i = 0; text[i];) {
        if (use_limit && i >= byte_limit) break;
        uint32_t cp = 0;
        size_t adv = util_utf8_decode(text + i, &cp);
        if (!adv) break;
        const stbtt_packedchar *g = glyph_for(f, style, cp);
        if (prev)
            pen += (int)(f->scale[style] *
                         stbtt_GetCodepointKernAdvance(&f->info, (int)prev, (int)cp));
        int gw = (int)(g->x1 - g->x0);
        int gh = (int)(g->y1 - g->y0);
        if (gw > 0 && gh > 0) {
            float gx = (float)(pen + (int)floorf(g->xoff + 0.5f));
            float gy = (float)(baseline + (int)floorf(g->yoff + 0.5f));
            // Every glyph costs a quad from the shared per-frame pool, so do not
            // submit the ones that are entirely off screen (long scrolled lists).
            if (gx + (float)gw >= 0.f && gx <= (float)VW_SCREEN_W &&
                gy + (float)gh >= 0.f && gy <= (float)VW_SCREEN_H)
                vita2d_draw_texture_tint_part(f->atlas, gx, gy, g->x0, g->y0, (float)gw,
                                              (float)gh, color);
        }
        pen += (int)ceilf(g->xadvance);
        prev = cp;
        i += (int)adv;
    }
}

void draw_text(VwFontFace face, VwTextStyle style, int x, int y, uint32_t color,
               const char *text) {
    draw_run(face, style, x, y, color, text, 0, false);
}

void draw_text_right(VwFontFace face, VwTextStyle style, int right_x, int y, uint32_t color,
                     const char *text) {
    int w = text_width(face, style, text);
    draw_run(face, style, right_x - w, y, color, text, 0, false);
}

void draw_text_center(VwFontFace face, VwTextStyle style, int center_x, int y, uint32_t color,
                      const char *text) {
    int w = text_width(face, style, text);
    draw_run(face, style, center_x - w / 2, y, color, text, 0, false);
}

static int fit_prefix(const Face *f, VwTextStyle style, const char *text, int max_w) {
    int best = 0;
    int len = (int)strlen(text);
    for (int i = 1; i <= len; ++i) {
        if (((unsigned char)text[i] & 0xC0) == 0x80) continue;
        if (measure_n(f, style, text, i) <= max_w)
            best = i;
        else
            break;
    }
    return best;
}

void draw_text_clipped(VwFontFace face, VwTextStyle style, int x, int y, int max_w,
                       uint32_t color, const char *text) {
    if (!text) return;
    const Face *f = &s_faces[face];
    if (!f->ok) return;
    if (measure_n(f, style, text, (int)strlen(text)) <= max_w) {
        draw_run(face, style, x, y, color, text, 0, false);
        return;
    }
    static const char ellipsis[] = "\xE2\x80\xA6";
    int ew = measure_n(f, style, ellipsis, 3);
    int avail = max_w - ew;
    if (avail <= 0) return;
    int take = fit_prefix(f, style, text, avail);
    // Trim trailing spaces so the ellipsis does not float away from the text.
    while (take > 0 && text[take - 1] == ' ') take--;
    if (take > 0) draw_run(face, style, x, y, color, text, take, true);
    draw_run(face, style, x + measure_n(f, style, text, take), y, color, ellipsis, 0, false);
}

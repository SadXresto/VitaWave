#include "ui/draw.h"

#include "core/util.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

#include <psp2/gxm.h>

#define MAX_VERTS 192
#define CORNER_SEGMENTS 6

uint32_t vw_rgba(int r, int g, int b, int a) {
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    a = a < 0 ? 0 : (a > 255 ? 255 : a);
    return VW_RGBA((uint32_t)r, (uint32_t)g, (uint32_t)b, (uint32_t)a);
}

uint32_t vw_alpha(uint32_t color, float mul) {
    if (mul < 0.f) mul = 0.f;
    if (mul > 1.f) mul = 1.f;
    uint32_t a = (color >> 24) & 0xFF;
    uint32_t na = (uint32_t)((float)a * mul + 0.5f);
    return (color & 0x00FFFFFFu) | (na << 24);
}

uint32_t vw_color_apply_alpha(uint32_t color, float a) { return vw_alpha(color, a); }

uint32_t vw_lerp_color(uint32_t a, uint32_t b, float t) {
    if (t <= 0.f) return a;
    if (t >= 1.f) return b;
    int ar = (int)(a & 0xFF), ag = (int)((a >> 8) & 0xFF), ab = (int)((a >> 16) & 0xFF),
        aa = (int)((a >> 24) & 0xFF);
    int br = (int)(b & 0xFF), bg = (int)((b >> 8) & 0xFF), bb = (int)((b >> 16) & 0xFF),
        ba = (int)((b >> 24) & 0xFF);
    return vw_rgba((int)(ar + (br - ar) * t + 0.5f), (int)(ag + (bg - ag) * t + 0.5f),
                   (int)(ab + (bb - ab) * t + 0.5f), (int)(aa + (ba - aa) * t + 0.5f));
}

void vw_rect(float x, float y, float w, float h, uint32_t color) {
    if (w <= 0.f || h <= 0.f || !(color >> 24)) return;
    vita2d_draw_rectangle(x, y, w, h, color);
}

void vw_rect_gradient(float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
    if (w <= 0.f || h <= 0.f) return;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        6 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    for (int i = 0; i < 6; ++i) v[i].z = 0.5f;
    v[0].x = x;
    v[0].y = y;
    v[0].color = top;
    v[1].x = x + w;
    v[1].y = y;
    v[1].color = top;
    v[2].x = x + w;
    v[2].y = y + h;
    v[2].color = bottom;
    v[3].x = x;
    v[3].y = y;
    v[3].color = top;
    v[4].x = x + w;
    v[4].y = y + h;
    v[4].color = bottom;
    v[5].x = x;
    v[5].y = y + h;
    v[5].color = bottom;
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, 6);
}

// ---------------------------------------------------------------------------
// Rounded rectangles: a centre rect, four edge rects and four corner fans.
// Every vertex colour is interpolated by y so the gradient variant reuses the
// same geometry as the flat one.
// ---------------------------------------------------------------------------
typedef struct {
    vita2d_color_vertex v[MAX_VERTS];
    int                 n;
    float               top_y;
    float               height;
    uint32_t            top;
    uint32_t            bottom;
    bool                gradient;
} Build;

static uint32_t color_at(Build *b, float y) {
    if (!b->gradient) return b->top;
    float t = b->height > 0.f ? (y - b->top_y) / b->height : 0.f;
    return vw_lerp_color(b->top, b->bottom, util_clampf(t, 0.f, 1.f));
}

static void put(Build *b, float x, float y) {
    if (b->n >= MAX_VERTS) return;
    vita2d_color_vertex *v = &b->v[b->n++];
    v->x = x;
    v->y = y;
    v->z = 0.5f;
    v->color = color_at(b, y);
}

static void tri(Build *b, float x1, float y1, float x2, float y2, float x3, float y3) {
    put(b, x1, y1);
    put(b, x2, y2);
    put(b, x3, y3);
}

static void quad(Build *b, float x1, float y1, float x2, float y2, float x3, float y3, float x4,
                 float y4) {
    tri(b, x1, y1, x2, y2, x3, y3);
    tri(b, x1, y1, x3, y3, x4, y4);
}

static void corner(Build *b, float cx, float cy, float r, float a0, float a1) {
    float px = cx + r * cosf(a0);
    float py = cy + r * sinf(a0);
    for (int i = 1; i <= CORNER_SEGMENTS; ++i) {
        float a = a0 + (a1 - a0) * (float)i / (float)CORNER_SEGMENTS;
        float nx = cx + r * cosf(a);
        float ny = cy + r * sinf(a);
        tri(b, cx, cy, px, py, nx, ny);
        px = nx;
        py = ny;
    }
}

static void build_round_rect(float x, float y, float w, float h, float r, uint32_t top,
                             uint32_t bottom, bool gradient, Build *b) {
    memset(b, 0, sizeof *b);
    b->top_y = y;
    b->height = h;
    b->top = top;
    b->bottom = bottom;
    b->gradient = gradient;
    float maxr = (w < h ? w : h) * 0.5f;
    if (r > maxr) r = maxr;
    if (r < 0.f) r = 0.f;
    float x0 = x + r, x1 = x + w - r;
    float y0 = y + r, y1 = y + h - r;
    const float PI = 3.14159265f;

    quad(b, x0, y, x1, y, x1, y0, x0, y0);          // top edge
    quad(b, x0, y1, x1, y1, x1, y + h, x0, y + h);  // bottom edge
    quad(b, x, y0, x0, y0, x0, y1, x, y1);          // left edge
    quad(b, x1, y0, x + w, y0, x + w, y1, x1, y1);  // right edge
    quad(b, x0, y0, x1, y0, x1, y1, x0, y1);        // centre
    if (r > 0.5f) {
        corner(b, x0, y0, r, PI, PI * 1.5f);            // top-left
        corner(b, x1, y0, r, PI * 1.5f, PI * 2.f);      // top-right
        corner(b, x1, y1, r, 0.f, PI * 0.5f);           // bottom-right
        corner(b, x0, y1, r, PI * 0.5f, PI);            // bottom-left
    }
}

void vw_round_rect(float x, float y, float w, float h, float radius, uint32_t color) {
    if (w <= 0.f || h <= 0.f || !(color >> 24)) return;
    // GXM reads this buffer after the call returns, so it cannot be on the
    // stack: take it from the per-frame pool, which lives until swap_buffers.
    Build *b = (Build *)vita2d_pool_memalign(sizeof(Build), 4);
    if (!b) return;
    build_round_rect(x, y, w, h, radius, color, color, false, b);
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, b->v, (size_t)b->n);
}

void vw_round_rect_gradient(float x, float y, float w, float h, float radius, uint32_t top,
                            uint32_t bottom) {
    if (w <= 0.f || h <= 0.f) return;
    Build *b = (Build *)vita2d_pool_memalign(sizeof(Build), 4);
    if (!b) return;
    build_round_rect(x, y, w, h, radius, top, bottom, true, b);
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, b->v, (size_t)b->n);
}

void vw_circle(float cx, float cy, float radius, uint32_t color) {
    if (radius <= 0.f || !(color >> 24)) return;
    vita2d_draw_fill_circle(cx, cy, radius, color);
}

void vw_ring(float cx, float cy, float radius, float thickness, uint32_t color) {
    if (radius <= 0.f || thickness <= 0.f || !(color >> 24)) return;
    const int segs = 40;
    float inner = radius - thickness;
    if (inner < 0.f) inner = 0.f;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        (size_t)(segs * 6) * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    int n = 0;
    for (int i = 0; i < segs; ++i) {
        float a0 = (float)i / segs * 6.2831853f;
        float a1 = (float)(i + 1) / segs * 6.2831853f;
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        float ox0 = cx + radius * c0, oy0 = cy + radius * s0;
        float ox1 = cx + radius * c1, oy1 = cy + radius * s1;
        float ix0 = cx + inner * c0, iy0 = cy + inner * s0;
        float ix1 = cx + inner * c1, iy1 = cy + inner * s1;
        v[n++] = (vita2d_color_vertex){ox0, oy0, 0.5f, color};
        v[n++] = (vita2d_color_vertex){ox1, oy1, 0.5f, color};
        v[n++] = (vita2d_color_vertex){ix1, iy1, 0.5f, color};
        v[n++] = (vita2d_color_vertex){ox0, oy0, 0.5f, color};
        v[n++] = (vita2d_color_vertex){ix1, iy1, 0.5f, color};
        v[n++] = (vita2d_color_vertex){ix0, iy0, 0.5f, color};
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, (size_t)n);
}

void vw_line(float x0, float y0, float x1, float y1, float thickness, uint32_t color) {
    if (thickness <= 0.f || !(color >> 24)) return;
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.0001f) return;
    float nx = -dy / len * thickness * 0.5f;
    float ny = dx / len * thickness * 0.5f;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        6 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    v[0] = (vita2d_color_vertex){x0 + nx, y0 + ny, 0.5f, color};
    v[1] = (vita2d_color_vertex){x1 + nx, y1 + ny, 0.5f, color};
    v[2] = (vita2d_color_vertex){x1 - nx, y1 - ny, 0.5f, color};
    v[3] = (vita2d_color_vertex){x0 + nx, y0 + ny, 0.5f, color};
    v[4] = (vita2d_color_vertex){x1 - nx, y1 - ny, 0.5f, color};
    v[5] = (vita2d_color_vertex){x0 - nx, y0 - ny, 0.5f, color};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, 6);
}

void vw_soft_shadow(float x, float y, float w, float h, float radius, float spread,
                    uint32_t color, int steps) {
    if (steps <= 0 || spread <= 0.f) return;
    float base_a = (float)((color >> 24) & 0xFF);
    for (int i = 0; i < steps; ++i) {
        float t = (float)(i + 1) / (float)steps;
        float e = spread * t;
        float fade = (1.f - t);
        uint32_t c = (color & 0x00FFFFFFu) |
                     ((uint32_t)(base_a * fade * fade * 0.5f) << 24);
        vw_round_rect(x - e, y - e, w + e * 2.f, h + e * 2.f, radius + e, c);
    }
}

void vw_scissor(float x, float y, float w, float h) {
    float fx0 = floorf(x), fy0 = floorf(y);
    float fx1 = ceilf(x + w), fy1 = ceilf(y + h);
    // A NaN or infinite rectangle reaching the GXM scissor is a driver fault,
    // so anything suspect falls back to no clipping at all.
    if (!isfinite(fx0) || !isfinite(fy0) || !isfinite(fx1) || !isfinite(fy1)) {
        vw_scissor_reset();
        return;
    }
    int x0 = (int)fx0, y0 = (int)fy0, x1 = (int)fx1, y1 = (int)fy1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 > 960) x0 = 960;
    if (y0 > 544) y0 = 544;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    if (x1 > 960) x1 = 960;
    if (y1 > 544) y1 = 544;
    vita2d_set_clip_rectangle(x0, y0, x1, y1);
}

void vw_scissor_reset(void) { vita2d_set_clip_rectangle(0, 0, 960, 544); }

void vw_texture_cover(vita2d_texture *tex, float x, float y, float w, float h) {
    if (!tex || w <= 0.f || h <= 0.f) return;
    float tw = (float)vita2d_texture_get_width(tex);
    float th = (float)vita2d_texture_get_height(tex);
    if (tw <= 0.f || th <= 0.f) return;
    float scale = fmaxf(w / tw, h / th);
    float src_w = w / scale;
    float src_h = h / scale;
    if (src_w > tw) src_w = tw;
    if (src_h > th) src_h = th;
    float sx = (tw - src_w) * 0.5f;
    float sy = (th - src_h) * 0.5f;
    vita2d_draw_texture_part_scale(tex, x, y, sx, sy, src_w, src_h, scale, scale);
}

void vw_texture_cover_tint(vita2d_texture *tex, float x, float y, float w, float h,
                           uint32_t color, float dim) {
    if (!tex || w <= 0.f || h <= 0.f) return;
    float tw = (float)vita2d_texture_get_width(tex);
    float th = (float)vita2d_texture_get_height(tex);
    if (tw <= 0.f || th <= 0.f) return;
    float scale = fmaxf(w / tw, h / th);
    float src_w = w / scale;
    float src_h = h / scale;
    if (src_w > tw) src_w = tw;
    if (src_h > th) src_h = th;
    float sx = (tw - src_w) * 0.5f;
    float sy = (th - src_h) * 0.5f;
    uint32_t tint = vw_lerp_color(VW_RGBA(0, 0, 0, 255), color, 1.f - dim);
    vita2d_draw_texture_tint_part_scale(tex, x, y, sx, sy, src_w, src_h, scale, scale, tint);
}

void vw_equalizer(float x, float y, float w, float h, float phase, uint32_t color) {
    const int bars = 4;
    float gap = w * 0.18f;
    float bw = (w - gap * (bars - 1)) / bars;
    for (int i = 0; i < bars; ++i) {
        float s = sinf(phase * 2.3f + (float)i * 1.7f);
        float t = 0.35f + 0.65f * (0.5f + 0.5f * s);
        float bh = h * t;
        vw_round_rect(x + i * (bw + gap), y + (h - bh), bw, bh, bw * 0.5f, color);
    }
}

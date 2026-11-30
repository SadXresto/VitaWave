#include "ui/widgets.h"

#include "ui/artwork.h"
#include "ui/draw.h"
#include "ui/theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <psp2/gxm.h>

#define PI 3.14159265f

bool vw_rect_hit(VwRect r, float px, float py) {
    return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
}

void vw_triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color) {
    // Pool memory: the GPU reads the vertices after this function returns.
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        3 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    v[0] = (vita2d_color_vertex){x0, y0, 0.5f, color};
    v[1] = (vita2d_color_vertex){x1, y1, 0.5f, color};
    v[2] = (vita2d_color_vertex){x2, y2, 0.5f, color};
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, 3);
}

void vw_arc(float cx, float cy, float radius, float thickness, float a0, float a1,
            uint32_t color) {
    if (radius <= 0.f || thickness <= 0.f) return;
    float span = a1 - a0;
    int   segs = (int)(fabsf(span) / 0.18f);
    if (segs < 4) segs = 4;
    if (segs > 64) segs = 64;
    float inner = radius - thickness * 0.5f;
    float outer = radius + thickness * 0.5f;
    if (inner < 0.f) inner = 0.f;
    float step = span / (float)segs;
    for (int i = 0; i < segs; ++i) {
        float t0 = a0 + step * (float)i;
        float t1 = t0 + step;
        float c0 = cosf(t0), s0 = sinf(t0);
        float c1 = cosf(t1), s1 = sinf(t1);
        float ox0 = cx + c0 * outer, oy0 = cy + s0 * outer;
        float ox1 = cx + c1 * outer, oy1 = cy + s1 * outer;
        float ix0 = cx + c0 * inner, iy0 = cy + s0 * inner;
        float ix1 = cx + c1 * inner, iy1 = cy + s1 * inner;
        vw_triangle(ox0, oy0, ox1, oy1, ix0, iy0, color);
        vw_triangle(ox1, oy1, ix1, iy1, ix0, iy0, color);
    }
}

// ---------------------------------------------------------------------------
// Icon set - geometric, drawn at any size, no texture atlas needed.
// ---------------------------------------------------------------------------
void vw_icon(VwIcon icon, float cx, float cy, float s, uint32_t color) {
    if (s <= 0.f || !(color >> 24)) return;
    float h = s * 0.5f;
    switch (icon) {
    case ICON_HOME:
        vw_triangle(cx - h * 0.98f, cy - h * 0.02f, cx, cy - h * 0.92f, cx + h * 0.98f,
                    cy - h * 0.02f, color);
        vw_round_rect(cx - h * 0.66f, cy - h * 0.14f, h * 1.32f, h * 0.92f, h * 0.16f, color);
        break;
    case ICON_RADIO:
        vw_circle(cx, cy + h * 0.58f, h * 0.17f, color);
        vw_arc(cx, cy + h * 0.55f, h * 0.5f, h * 0.18f, -PI * 0.86f, -PI * 0.14f, color);
        vw_arc(cx, cy + h * 0.55f, h * 0.86f, h * 0.18f, -PI * 0.84f, -PI * 0.16f, color);
        break;
    case ICON_LIBRARY:
        vw_round_rect(cx - h * 0.82f, cy - h * 0.52f, h * 0.3f, h * 1.02f, h * 0.08f, color);
        vw_round_rect(cx - h * 0.28f, cy - h * 0.86f, h * 0.3f, h * 1.36f, h * 0.08f, color);
        vw_round_rect(cx + h * 0.26f, cy - h * 0.4f, h * 0.3f, h * 0.9f, h * 0.08f, color);
        break;
    case ICON_SEARCH:
        vw_ring(cx - h * 0.1f, cy - h * 0.12f, h * 0.56f, h * 0.17f, color);
        vw_line(cx + h * 0.26f, cy + h * 0.22f, cx + h * 0.72f, cy + h * 0.72f, h * 0.19f, color);
        break;
    case ICON_PLAYLIST:
        for (int i = -1; i <= 1; ++i) {
            float y = cy + (float)i * h * 0.5f;
            vw_circle(cx - h * 0.68f, y, h * 0.13f, color);
            vw_round_rect(cx - h * 0.4f, y - h * 0.06f, h * 1.12f, h * 0.13f, h * 0.06f, color);
        }
        break;
    case ICON_HEART:
        vw_circle(cx - h * 0.34f, cy - h * 0.22f, h * 0.38f, color);
        vw_circle(cx + h * 0.34f, cy - h * 0.22f, h * 0.38f, color);
        vw_triangle(cx - h * 0.71f, cy - h * 0.13f, cx + h * 0.71f, cy - h * 0.13f, cx,
                    cy + h * 0.8f, color);
        break;
    case ICON_SETTINGS:
        vw_ring(cx, cy, h * 0.42f, h * 0.24f, color);
        for (int i = 0; i < 8; ++i) {
            float a = (float)i * PI / 4.f;
            vw_circle(cx + cosf(a) * h * 0.78f, cy + sinf(a) * h * 0.78f, h * 0.14f, color);
        }
        break;
    case ICON_PLAY:
        vw_triangle(cx - h * 0.48f, cy - h * 0.66f, cx - h * 0.48f, cy + h * 0.66f, cx + h * 0.7f,
                    cy, color);
        break;
    case ICON_PAUSE:
        vw_round_rect(cx - h * 0.5f, cy - h * 0.62f, h * 0.34f, h * 1.24f, h * 0.08f, color);
        vw_round_rect(cx + h * 0.16f, cy - h * 0.62f, h * 0.34f, h * 1.24f, h * 0.08f, color);
        break;
    case ICON_NEXT:
        vw_triangle(cx - h * 0.72f, cy - h * 0.58f, cx - h * 0.72f, cy + h * 0.58f, cx + h * 0.22f,
                    cy, color);
        vw_round_rect(cx + h * 0.3f, cy - h * 0.58f, h * 0.28f, h * 1.16f, h * 0.06f, color);
        break;
    case ICON_PREV:
        vw_triangle(cx + h * 0.72f, cy - h * 0.58f, cx + h * 0.72f, cy + h * 0.58f, cx - h * 0.22f,
                    cy, color);
        vw_round_rect(cx - h * 0.58f, cy - h * 0.58f, h * 0.28f, h * 1.16f, h * 0.06f, color);
        break;
    case ICON_SHUFFLE:
        vw_line(cx - h * 0.78f, cy - h * 0.48f, cx + h * 0.5f, cy + h * 0.46f, h * 0.15f, color);
        vw_line(cx - h * 0.78f, cy + h * 0.48f, cx + h * 0.5f, cy - h * 0.46f, h * 0.15f, color);
        vw_triangle(cx + h * 0.42f, cy + h * 0.16f, cx + h * 0.42f, cy + h * 0.74f, cx + h * 0.86f,
                    cy + h * 0.46f, color);
        vw_triangle(cx + h * 0.42f, cy - h * 0.16f, cx + h * 0.42f, cy - h * 0.74f, cx + h * 0.86f,
                    cy - h * 0.46f, color);
        break;
    case ICON_REPEAT:
        vw_arc(cx, cy, h * 0.7f, h * 0.16f, -PI * 0.42f, PI * 1.42f, color);
        vw_triangle(cx + h * 0.42f, cy - h * 0.9f, cx + h * 0.92f, cy - h * 0.62f, cx + h * 0.42f,
                    cy - h * 0.28f, color);
        break;
    case ICON_REPEAT_ONE:
        vw_arc(cx, cy, h * 0.7f, h * 0.16f, -PI * 0.42f, PI * 1.42f, color);
        vw_triangle(cx + h * 0.42f, cy - h * 0.9f, cx + h * 0.92f, cy - h * 0.62f, cx + h * 0.42f,
                    cy - h * 0.28f, color);
        vw_round_rect(cx - h * 0.05f, cy - h * 0.42f, h * 0.14f, h * 0.84f, h * 0.06f, color);
        vw_triangle(cx - h * 0.05f, cy - h * 0.42f, cx - h * 0.36f, cy - h * 0.14f, cx - h * 0.05f,
                    cy - h * 0.02f, color);
        break;
    case ICON_VOLUME:
        vw_round_rect(cx - h * 0.86f, cy - h * 0.22f, h * 0.3f, h * 0.44f, h * 0.05f, color);
        vw_triangle(cx - h * 0.58f, cy - h * 0.22f, cx - h * 0.58f, cy + h * 0.22f, cx - h * 0.14f,
                    cy + h * 0.55f, color);
        vw_triangle(cx - h * 0.58f, cy - h * 0.22f, cx - h * 0.14f, cy + h * 0.55f, cx - h * 0.14f,
                    cy - h * 0.55f, color);
        vw_arc(cx + h * 0.02f, cy, h * 0.46f, h * 0.14f, -PI * 0.32f, PI * 0.32f, color);
        vw_arc(cx + h * 0.02f, cy, h * 0.86f, h * 0.14f, -PI * 0.3f, PI * 0.3f, color);
        break;
    case ICON_QUEUE:
        for (int i = -1; i <= 1; ++i) {
            float y = cy + (float)i * h * 0.5f;
            vw_round_rect(cx - h * 0.86f, y - h * 0.06f, h * 0.86f, h * 0.13f, h * 0.06f, color);
        }
        vw_triangle(cx + h * 0.22f, cy - h * 0.42f, cx + h * 0.22f, cy + h * 0.42f, cx + h * 0.82f,
                    cy, color);
        break;
    case ICON_PLUS:
        vw_round_rect(cx - h * 0.72f, cy - h * 0.1f, h * 1.44f, h * 0.2f, h * 0.1f, color);
        vw_round_rect(cx - h * 0.1f, cy - h * 0.72f, h * 0.2f, h * 1.44f, h * 0.1f, color);
        break;
    case ICON_CLOSE:
        vw_line(cx - h * 0.55f, cy - h * 0.55f, cx + h * 0.55f, cy + h * 0.55f, h * 0.18f, color);
        vw_line(cx + h * 0.55f, cy - h * 0.55f, cx - h * 0.55f, cy + h * 0.55f, h * 0.18f, color);
        break;
    case ICON_CHECK:
        vw_line(cx - h * 0.72f, cy + h * 0.02f, cx - h * 0.16f, cy + h * 0.58f, h * 0.2f, color);
        vw_line(cx - h * 0.16f, cy + h * 0.58f, cx + h * 0.74f, cy - h * 0.56f, h * 0.2f, color);
        break;
    case ICON_WIFI:
        vw_circle(cx, cy + h * 0.52f, h * 0.14f, color);
        vw_arc(cx, cy + h * 0.56f, h * 0.42f, h * 0.16f, -PI * 0.78f, -PI * 0.22f, color);
        vw_arc(cx, cy + h * 0.56f, h * 0.76f, h * 0.16f, -PI * 0.78f, -PI * 0.22f, color);
        break;
    case ICON_REFRESH:
        vw_arc(cx, cy, h * 0.66f, h * 0.17f, -PI * 0.85f, PI * 0.72f, color);
        vw_triangle(cx - h * 0.86f, cy - h * 0.52f, cx - h * 0.24f, cy - h * 0.62f, cx - h * 0.62f,
                    cy + h * 0.02f, color);
        break;
    case ICON_TRASH:
        vw_round_rect(cx - h * 0.6f, cy - h * 0.34f, h * 0.32f, h * 0.06f, h * 0.03f, color);
        vw_round_rect(cx - h * 0.52f, cy - h * 0.4f, h * 1.04f, h * 0.14f, h * 0.05f, color);
        vw_round_rect(cx - h * 0.2f, cy - h * 0.56f, h * 0.4f, h * 0.12f, h * 0.05f, color);
        vw_round_rect(cx - h * 0.44f, cy - h * 0.2f, h * 0.88f, h * 0.84f, h * 0.12f, color);
        break;
    case ICON_BACK:
        vw_line(cx + h * 0.34f, cy - h * 0.6f, cx - h * 0.28f, cy, h * 0.22f, color);
        vw_line(cx - h * 0.28f, cy, cx + h * 0.34f, cy + h * 0.6f, h * 0.22f, color);
        break;
    case ICON_MUSIC:
        vw_round_rect(cx + h * 0.16f, cy - h * 0.78f, h * 0.14f, h * 1.06f, h * 0.06f, color);
        vw_triangle(cx + h * 0.3f, cy - h * 0.78f, cx + h * 0.3f, cy - h * 0.24f, cx + h * 0.82f,
                    cy - h * 0.44f, color);
        vw_circle(cx - h * 0.06f, cy + h * 0.5f, h * 0.36f, color);
        break;
    case ICON_DOWNLOAD:
        vw_round_rect(cx - h * 0.1f, cy - h * 0.8f, h * 0.2f, h * 0.72f, h * 0.08f, color);
        vw_triangle(cx - h * 0.42f, cy - h * 0.14f, cx + h * 0.42f, cy - h * 0.14f, cx, cy + h * 0.34f,
                    color);
        vw_round_rect(cx - h * 0.66f, cy + h * 0.52f, h * 1.32f, h * 0.18f, h * 0.09f, color);
        break;
    case ICON_CLOCK:
        vw_ring(cx, cy, h * 0.72f, h * 0.15f, color);
        vw_line(cx, cy, cx, cy - h * 0.4f, h * 0.13f, color);
        vw_line(cx, cy, cx + h * 0.34f, cy + h * 0.12f, h * 0.13f, color);
        break;
    default:
        break;
    }
}

void vw_icon_button(float cx, float cy, float r, VwIcon icon, bool focused) {
    vw_circle(cx, cy, r, focused ? VW_RGBA(64, 140, 255, 60) : VW_C_PANEL2);
    if (focused) vw_ring(cx, cy, r - 1.f, 2.f, VW_C_ACCENT);
    vw_icon(icon, cx, cy, r * 0.86f, focused ? VW_C_TEXT : VW_C_TEXT_DIM);
}

void vw_icon_button_accent(float cx, float cy, float r, VwIcon icon, bool focused) {
    vw_soft_shadow(cx - r, cy - r, r * 2.f, r * 2.f, r, 16.f, VW_RGBA(64, 140, 255, 90), 5);
    vw_circle(cx, cy, r, focused ? VW_C_ACCENT_HI : VW_C_ACCENT);
    vw_icon(icon, cx, cy, r * 0.9f, VW_C_BG);
}

// ---------------------------------------------------------------------------
// Text / layout widgets
// ---------------------------------------------------------------------------
void vw_heading(const char *title, const char *subtitle, float x, float y, float w) {
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_TITLE, (int)x, (int)y, (int)w, VW_C_TEXT, title);
    if (subtitle && subtitle[0])
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)x, (int)y + 40, (int)w,
                          VW_C_TEXT_DIM, subtitle);
}

void vw_card(float x, float y, float w, float h, float radius, bool focused) {
    if (focused) vw_round_rect(x - 1.5f, y - 1.5f, w + 3.f, h + 3.f, radius + 1.5f,
                               VW_RGBA(64, 140, 255, 150));
    vw_round_rect(x, y, w, h, radius, focused ? VW_RGBA(19, 27, 44, 255) : VW_C_PANEL);
}

float vw_chip_width(const char *label) {
    return (float)text_width(VW_FONT_MEDIUM, VW_TEXT_SMALL, label) + 30.f;
}

void vw_chip(float x, float y, const char *label, bool active, bool focused) {
    float w = vw_chip_width(label);
    float h = 30.f;
    if (active) {
        vw_round_rect(x, y, w, h, h * 0.5f, VW_C_ACCENT);
        draw_text_center(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)(x + w * 0.5f), (int)(y + 7.f),
                         VW_C_BG, label);
    } else {
        vw_round_rect(x, y, w, h, h * 0.5f, focused ? VW_RGBA(64, 140, 255, 34) : VW_C_PANEL2);
        draw_text_center(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)(x + w * 0.5f), (int)(y + 7.f),
                         focused ? VW_C_TEXT : VW_C_TEXT_DIM, label);
        if (focused) {
            // thin accent underline so focus is visible on black
            vw_round_rect(x + w * 0.22f, y + h - 2.f, w * 0.56f, 2.f, 1.f, VW_C_ACCENT);
        }
    }
}

void vw_progress(float x, float y, float w, float h, float factor) {
    if (factor < 0.f) factor = 0.f;
    if (factor > 1.f) factor = 1.f;
    vw_round_rect(x, y, w, h, h * 0.5f, VW_RGBA(255, 255, 255, 26));
    float fw = w * factor;
    if (fw > 1.f) vw_round_rect(x, y, fw, h, h * 0.5f, VW_C_ACCENT);
    float kx = x + fw;
    if (kx < x + h * 0.5f) kx = x + h * 0.5f;
    if (kx > x + w - h * 0.5f) kx = x + w - h * 0.5f;
    vw_circle(kx, y + h * 0.5f, h * 0.85f, VW_C_TEXT);
}

void vw_slider(float x, float y, float w, float value, bool focused, bool enabled) {
    if (value < 0.f) value = 0.f;
    if (value > 1.f) value = 1.f;
    uint32_t track = enabled ? VW_RGBA(255, 255, 255, 28) : VW_RGBA(255, 255, 255, 12);
    uint32_t fill = enabled ? (focused ? VW_C_ACCENT_HI : VW_C_ACCENT) : VW_C_TEXT_FAINT;
    vw_round_rect(x, y + 4.f, w, 4.f, 2.f, track);
    vw_round_rect(x, y + 4.f, w * value, 4.f, 2.f, fill);
    float kx = x + w * value;
    if (kx < x) kx = x;
    if (kx > x + w) kx = x + w;
    if (focused) vw_circle(kx, y + 6.f, 7.f, VW_C_TEXT);
    else vw_circle(kx, y + 6.f, 5.f, VW_C_TEXT);
}

void vw_toggle(float x, float y, bool on, bool focused) {
    float w = 46.f, h = 26.f;
    vw_round_rect(x, y, w, h, h * 0.5f, on ? (focused ? VW_C_ACCENT_HI : VW_C_ACCENT)
                                           : VW_C_PANEL3);
    vw_circle(on ? x + w - h * 0.5f : x + h * 0.5f, y + h * 0.5f, h * 0.36f,
              on ? VW_C_BG : VW_C_TEXT_DIM);
    if (focused) vw_ring(x + w * 0.5f, y + h * 0.5f, h * 0.85f, 1.5f, VW_RGBA(64, 140, 255, 120));
}

void vw_empty_state(VwIcon icon, const char *title, const char *hint, float x, float y, float w,
                    float h) {
    float cx = x + w * 0.5f;
    float cy = y + h * 0.5f;
    vw_circle(cx, cy - 54.f, 34.f, VW_C_PANEL2);
    vw_icon(icon, cx, cy - 54.f, 30.f, VW_C_TEXT_FAINT);
    draw_text_center(VW_FONT_MEDIUM, VW_TEXT_MED, (int)cx, (int)(cy + 2.f), VW_C_TEXT_DIM, title);
    if (hint && hint[0])
        draw_text_center(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)cx, (int)(cy + 30.f),
                         VW_C_TEXT_FAINT, hint);
}

void vw_toast(const char *text, float alpha) {
    if (alpha <= 0.01f || !text || !text[0]) return;
    int   tw = text_width(VW_FONT_MEDIUM, VW_TEXT_SMALL, text);
    float w = (float)tw + 44.f;
    float x = (VW_SCREEN_W - w) * 0.5f;
    float y = VW_SCREEN_H - VW_MINI_BAR_H - 62.f;
    vw_round_rect_gradient(x, y, w, 42.f, 21.f, vw_alpha(VW_C_PANEL3, alpha),
                           vw_alpha(VW_C_PANEL2, alpha));
    draw_text_center(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)(x + w * 0.5f), (int)(y + 12.f),
                     vw_alpha(VW_C_TEXT, alpha), text);
}

void vw_scroll_indicator(float x, float y, float h, int count, int visible, int first) {
    if (count <= visible || visible <= 0) return;
    vw_round_rect(x, y, 3.f, h, 1.5f, VW_RGBA(255, 255, 255, 16));
    float thumb = h * (float)visible / (float)count;
    if (thumb < 20.f) thumb = 20.f;
    float max_first = (float)(count - visible);
    float t = max_first > 0.f ? (float)first / max_first : 0.f;
    vw_round_rect(x, y + (h - thumb) * t, 3.f, thumb, 1.5f, VW_RGBA(255, 255, 255, 90));
}

void vw_badge(float x, float y, const char *text, uint32_t color) {
    float w = (float)text_width(VW_FONT_MEDIUM, VW_TEXT_SMALL, text) + 18.f;
    vw_round_rect(x, y, w, 22.f, 11.f, vw_alpha(color, 0.18f));
    draw_text_center(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)(x + w * 0.5f), (int)(y + 3.f), color,
                     text);
}

void vw_tag(float x, float y, const char *text, uint32_t color) {
    float w = (float)text_width(VW_FONT_REGULAR, VW_TEXT_SMALL, text) + 14.f;
    vw_round_rect(x, y, w, 20.f, 5.f, vw_alpha(color, 0.16f));
    draw_text_center(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(x + w * 0.5f), (int)(y + 2.f), color,
                     text);
}

// ---------------------------------------------------------------------------
// Lists
// ---------------------------------------------------------------------------
void vw_list_init(VwList *l, float x, float y, float w, int count, int visible, float row_h,
                  int *focus, int *scroll) {
    l->x = x;
    l->y = y;
    l->w = w;
    l->row_h = row_h;
    l->visible = visible > 0 ? visible : 1;
    l->count = count;
    l->focus = focus;
    l->scroll = scroll;
    vw_list_clamp(l);
}

void vw_list_clamp(VwList *l) {
    int count = l->count;
    if (count <= 0) {
        *l->focus = 0;
        *l->scroll = 0;
        return;
    }
    if (*l->focus >= count) *l->focus = count - 1;
    if (*l->focus < 0) *l->focus = 0;
    if (*l->focus < *l->scroll) *l->scroll = *l->focus;
    if (*l->focus >= *l->scroll + l->visible) *l->scroll = *l->focus - l->visible + 1;
    if (*l->scroll > count - l->visible) *l->scroll = count - l->visible;
    if (*l->scroll < 0) *l->scroll = 0;
}

bool vw_list_nav(VwList *l, const VwInput *in) {
    int before = *l->focus;
    if (in->repeated[VW_BTN_UP]) (*l->focus)--;
    if (in->repeated[VW_BTN_DOWN]) (*l->focus)++;
    vw_list_clamp(l);
    return *l->focus != before;
}

bool vw_list_nav_h(VwList *l, const VwInput *in) {
    int before = *l->focus;
    if (in->repeated[VW_BTN_LEFT]) (*l->focus)--;
    if (in->repeated[VW_BTN_RIGHT]) (*l->focus)++;
    vw_list_clamp(l);
    return *l->focus != before;
}

float vw_list_row_y(const VwList *l, int index) {
    return l->y + (float)(index - *l->scroll) * l->row_h;
}

bool vw_list_row_hit(const VwList *l, float px, float py, int *index) {
    if (px < l->x || px > l->x + l->w) return false;
    if (py < l->y) return false;
    int row = (int)((py - l->y) / l->row_h);
    int idx = *l->scroll + row;
    if (row < 0 || row >= l->visible || idx < 0 || idx >= l->count) return false;
    if (index) *index = idx;
    return true;
}

void vw_row_highlight(float x, float y, float w, float h, bool selected) {
    if (!selected) return;
    vw_round_rect(x, y, w, h, 12.f, VW_RGBA(64, 140, 255, 22));
    vw_round_rect(x, y + 6.f, 3.f, h - 12.f, 1.5f, VW_C_ACCENT);
}

void vw_row_art(float x, float y, float size, const char *key, const char *source) {
    VwArt *art = artwork_request(key, source);
    vw_round_rect(x, y, size, size, 8.f, VW_C_PANEL2);
    if (artwork_ready(art)) {
        artwork_draw(art, x, y, size, size);
    } else {
        vw_icon(ICON_MUSIC, x + size * 0.5f, y + size * 0.5f, size * 0.4f, VW_C_TEXT_FAINT);
    }
}

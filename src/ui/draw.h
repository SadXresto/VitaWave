// VitaWave - immediate mode 2D primitives on top of vita2d
#ifndef VW_DRAW_H
#define VW_DRAW_H

#include <stdint.h>

#include <vita2d.h>

#define VW_RGBA(r, g, b, a) \
    ((uint32_t)((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) | \
                ((uint32_t)(a) << 24)))
#define VW_RGB(r, g, b) VW_RGBA(r, g, b, 255)

uint32_t vw_rgba(int r, int g, int b, int a);
uint32_t vw_alpha(uint32_t color, float mul);
uint32_t vw_lerp_color(uint32_t a, uint32_t b, float t);
uint32_t vw_color_apply_alpha(uint32_t color, float a);

void vw_rect(float x, float y, float w, float h, uint32_t color);
void vw_rect_gradient(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
void vw_round_rect(float x, float y, float w, float h, float radius, uint32_t color);
void vw_round_rect_gradient(float x, float y, float w, float h, float radius, uint32_t top,
                            uint32_t bottom);
void vw_circle(float cx, float cy, float radius, uint32_t color);
void vw_ring(float cx, float cy, float radius, float thickness, uint32_t color);
void vw_line(float x0, float y0, float x1, float y1, float thickness, uint32_t color);
// Soft glow behind a rounded rectangle (for artwork and focused cards).
void vw_soft_shadow(float x, float y, float w, float h, float radius, float spread,
                    uint32_t color, int steps);

void vw_scissor(float x, float y, float w, float h);
void vw_scissor_reset(void);

// Draws a texture scaled to fill the box, centre-cropped (album artwork).
void vw_texture_cover(vita2d_texture *tex, float x, float y, float w, float h);
void vw_texture_cover_tint(vita2d_texture *tex, float x, float y, float w, float h,
                           uint32_t color, float dim);

// Simple 3-band equaliser bars used as a "now playing" indicator.
void vw_equalizer(float x, float y, float w, float h, float phase, uint32_t color);

#endif

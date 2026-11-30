// VitaWave - shared UI widgets: icons, chips, sliders, list navigation
#ifndef VW_WIDGETS_H
#define VW_WIDGETS_H

#include <stdbool.h>

#include "input/input.h"
#include "ui/font.h"

typedef enum {
    ICON_HOME = 0,
    ICON_RADIO,
    ICON_LIBRARY,
    ICON_SEARCH,
    ICON_PLAYLIST,
    ICON_HEART,
    ICON_SETTINGS,
    ICON_PLAY,
    ICON_PAUSE,
    ICON_NEXT,
    ICON_PREV,
    ICON_SHUFFLE,
    ICON_REPEAT,
    ICON_REPEAT_ONE,
    ICON_VOLUME,
    ICON_QUEUE,
    ICON_PLUS,
    ICON_CLOSE,
    ICON_CHECK,
    ICON_WIFI,
    ICON_REFRESH,
    ICON_TRASH,
    ICON_BACK,
    ICON_MUSIC,
    ICON_DOWNLOAD,
    ICON_CLOCK,
    ICON_COUNT
} VwIcon;

typedef struct {
    float x, y, w, h;
} VwRect;

bool vw_rect_hit(VwRect r, float px, float py);

void vw_icon(VwIcon icon, float cx, float cy, float size, uint32_t color);
void vw_triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color);
void vw_arc(float cx, float cy, float radius, float thickness, float a0, float a1, uint32_t color);
void vw_icon_button(float cx, float cy, float r, VwIcon icon, bool focused);
void vw_icon_button_accent(float cx, float cy, float r, VwIcon icon, bool focused);

void vw_heading(const char *title, const char *subtitle, float x, float y, float w);
void vw_card(float x, float y, float w, float h, float radius, bool focused);
void vw_chip(float x, float y, const char *label, bool active, bool focused);
float vw_chip_width(const char *label);
void vw_progress(float x, float y, float w, float h, float factor);
void vw_slider(float x, float y, float w, float value, bool focused, bool enabled);
void vw_toggle(float x, float y, bool on, bool focused);
void vw_empty_state(VwIcon icon, const char *title, const char *hint, float x, float y, float w,
                    float h);
void vw_toast(const char *text, float alpha);
void vw_scroll_indicator(float x, float y, float h, int count, int visible, int first);
void vw_badge(float x, float y, const char *text, uint32_t color);
// Small "LIVE" / source tag.
void vw_tag(float x, float y, const char *text, uint32_t color);

// Vertically scrolling list with D-pad and touch support. Focus and scroll
// storage belongs to the screen, so each tab keeps its position.
typedef struct {
    float x, y, w, row_h;
    int   visible;
    int   count;
    int  *focus;
    int  *scroll;
} VwList;

void  vw_list_init(VwList *l, float x, float y, float w, int count, int visible, float row_h,
                   int *focus, int *scroll);
void  vw_list_clamp(VwList *l);
bool  vw_list_nav(VwList *l, const VwInput *in);
bool  vw_list_nav_h(VwList *l, const VwInput *in);
float vw_list_row_y(const VwList *l, int index);
bool  vw_list_row_hit(const VwList *l, float px, float py, int *index);
void  vw_row_highlight(float x, float y, float w, float h, bool selected);
void  vw_row_art(float x, float y, float size, const char *key, const char *source);

#endif

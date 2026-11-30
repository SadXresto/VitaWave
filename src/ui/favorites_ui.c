#include "app.h"

#include "core/util.h"
#include "ui/artwork.h"
#include "ui/draw.h"
#include "ui/font.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FAV_LIST_Y  108.f
#define FAV_ROW_H   56.f
#define FAV_VISIBLE 6

static void entry_subtitle(const VwEntry *e, char *out, size_t n) {
    if (e->artist[0] && e->album[0]) snprintf(out, n, "%s  -  %s", e->artist, e->album);
    else util_copy(out, n, e->artist[0] ? e->artist : e->album);
}

void screen_favorites_draw(App *a) {
    int count = a->store ? store_favorite_count(a->store) : 0;
    char subtitle[128];
    if (count == 0) util_copy(subtitle, sizeof subtitle, "Heart a track to keep it here");
    else snprintf(subtitle, sizeof subtitle, "%d track%s  -  stored on your memory card",
                  count, count == 1 ? "" : "s");
    vw_heading("Favourites", subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);

    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W),
                    (int)VW_CONTENT_Y + 8, VW_C_TEXT_FAINT, "Square: remove  -  Cross: play");

    if (count == 0) {
        vw_empty_state(ICON_HEART, "No favourites yet",
                       "Open the Library and press Square on a track to add it here.",
                       VW_CONTENT_X, FAV_LIST_Y, VW_CONTENT_W, 300.f);
        return;
    }

    int first = a->scroll[TAB_FAVORITES];
    if (first > count - FAV_VISIBLE) first = count - FAV_VISIBLE;
    if (first < 0) first = 0;

    for (int i = first; i < count && i < first + FAV_VISIBLE; ++i) {
        const VwEntry *e = store_favorite_at(a->store, i);
        if (!e) continue;
        float y = FAV_LIST_Y + (float)(i - first) * FAV_ROW_H;
        bool sel = a->focus[TAB_FAVORITES] == i;
        if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, FAV_ROW_H - 4.f, true);
        const char *art = e->art_url[0] ? e->art_url : e->path;
        if (e->kind == VW_ENTRY_STREAM && e->art_url[0])
            vw_row_art(VW_CONTENT_X + 6.f, y + 6.f, 40.f, e->art_url, e->art_url);
        else if (e->kind == VW_ENTRY_LOCAL)
            vw_row_art(VW_CONTENT_X + 6.f, y + 6.f, 40.f, art, art);
        else {
            vw_round_rect(VW_CONTENT_X + 6.f, y + 6.f, 40.f, 40.f, 10.f, VW_C_PANEL2);
            vw_icon(ICON_RADIO, VW_CONTENT_X + 26.f, y + 26.f, 20.f, VW_C_TEXT_FAINT);
        }

        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 58, (int)y + 6,
                          (int)VW_CONTENT_W - 190, VW_C_TEXT,
                          e->title[0] ? e->title : util_basename(e->path));
        char sub[300];
        entry_subtitle(e, sub, sizeof sub);
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 58, (int)y + 29,
                          (int)VW_CONTENT_W - 190, VW_C_TEXT_FAINT, sub);

        if (e->kind == VW_ENTRY_STREAM) {
            vw_tag(VW_CONTENT_X + VW_CONTENT_W - 66.f, y + 16.f, "STREAM", VW_C_ACCENT);
        } else if (e->duration_ms > 0) {
            char d[16];
            util_format_time(d, sizeof d, e->duration_ms / 1000);
            draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL,
                            (int)(VW_CONTENT_X + VW_CONTENT_W - 24.f), (int)y + 19,
                            VW_C_TEXT_FAINT, d);
        }
        vw_icon(ICON_HEART, VW_CONTENT_X + VW_CONTENT_W - 10.f, y + 28.f, 12.f, VW_C_ACCENT);
    }
    vw_scroll_indicator(VW_CONTENT_X + VW_CONTENT_W + 8.f, FAV_LIST_Y,
                        (float)FAV_VISIBLE * FAV_ROW_H - 6.f, count, FAV_VISIBLE, first);
}

void screen_favorites_input(App *a) {
    int count = a->store ? store_favorite_count(a->store) : 0;
    if (count <= 0) return;
    int *f = &a->focus[TAB_FAVORITES];
    if (*f >= count) *f = count - 1;
    if (*f < 0) *f = 0;
    if (a->in.repeated[VW_BTN_UP] && *f > 0) (*f)--;
    if (a->in.repeated[VW_BTN_DOWN] && *f < count - 1) (*f)++;
    if (*f < a->scroll[TAB_FAVORITES]) a->scroll[TAB_FAVORITES] = *f;
    if (*f >= a->scroll[TAB_FAVORITES] + FAV_VISIBLE)
        a->scroll[TAB_FAVORITES] = *f - FAV_VISIBLE + 1;
    if (a->scroll[TAB_FAVORITES] > count - FAV_VISIBLE)
        a->scroll[TAB_FAVORITES] = count - FAV_VISIBLE;
    if (a->scroll[TAB_FAVORITES] < 0) a->scroll[TAB_FAVORITES] = 0;

    if (a->in.touch_pressed) {
        int row = a->scroll[TAB_FAVORITES] + (int)((a->in.touch_y - FAV_LIST_Y) / FAV_ROW_H);
        if (a->in.touch_y >= FAV_LIST_Y && row >= 0 && row < count) {
            *f = row;
            a->in.pressed[VW_BTN_CONFIRM] = true;
        }
    }

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        VwEntry *queue = (VwEntry *)calloc((size_t)count, sizeof *queue);
        if (queue) {
            for (int i = 0; i < count; ++i) {
                const VwEntry *e = store_favorite_at(a->store, i);
                if (e) queue[i] = *e;
            }
            app_play_entry(a, &queue[*f], queue, count, *f, "Favourites");
            free(queue);
        }
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }

    if (a->in.pressed[VW_BTN_SQUARE]) {
        const VwEntry *e = store_favorite_at(a->store, *f);
        char name[160];
        char path[VW_PATH_MAX];
        util_copy(name, sizeof name, e && e->title[0] ? e->title : "Track");
        util_copy(path, sizeof path, e ? e->path : "");
        store_favorite_remove(a->store, *f);
        store_mark_dirty(a->store);
        if (path[0] && a->library) {
            int li = library_index_of_path(a->library, path);
            if (li >= 0) library_set_favorite(a->library, li, false);
        }
        app_toast(a, "Removed %s", name);
        if (*f >= store_favorite_count(a->store) && *f > 0) (*f)--;
        a->in.pressed[VW_BTN_SQUARE] = false;
    }
}

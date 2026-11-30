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

#define PL_LIST_Y  112.f
#define PL_ROW_H   56.f
#define PL_VISIBLE 6

static int  s_armed = -1;        // playlist index awaiting delete confirmation
static float s_armed_time;

static int list_rows(App *a) {
    if (!a->store) return 0;
    return store_playlist_count(a->store) + 1;   // + "New playlist"
}

static void create_playlist(App *a) {
    char name[64];
    int n = store_playlist_count(a->store) + 1;
    for (int attempt = 0; attempt < 99; ++attempt) {
        snprintf(name, sizeof name, "Playlist %d", n + attempt);
        if (!store_playlist_find(a->store, name)) break;
    }
    VwPlaylist *pl = store_playlist_create(a->store, name);
    if (!pl) {
        app_toast(a, "Playlist limit reached (32)");
        return;
    }
    store_mark_dirty(a->store);
    a->pl_open = store_playlist_count(a->store) - 1;
    a->focus[TAB_PLAYLISTS] = 0;
    a->scroll[TAB_PLAYLISTS] = 0;
    app_toast(a, "%s created", pl->name);
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
static void draw_playlist_list(App *a) {
    int count = store_playlist_count(a->store);
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W),
                    (int)VW_CONTENT_Y + 8, VW_C_TEXT_FAINT,
                    "Cross: open  -  Square: delete");

    int rows = list_rows(a);
    if (count == 0)
        rows = 1;

    int first = a->scroll[TAB_PLAYLISTS];
    if (first > rows - PL_VISIBLE) first = rows - PL_VISIBLE;
    if (first < 0) first = 0;

    for (int i = first; i < rows && i < first + PL_VISIBLE; ++i) {
        float y = PL_LIST_Y + (float)(i - first) * PL_ROW_H;
        bool sel = a->focus[TAB_PLAYLISTS] == i;
        if (i < count) {
            const VwPlaylist *pl = store_playlist_at(a->store, i);
            if (!pl) continue;
            if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, PL_ROW_H - 4.f, true);
            vw_round_rect(VW_CONTENT_X + 6.f, y + 6.f, 40.f, 40.f, 10.f,
                          sel ? VW_C_ACCENT_BG : VW_C_PANEL2);
            vw_icon(ICON_PLAYLIST, VW_CONTENT_X + 26.f, y + 26.f, 20.f,
                    sel ? VW_C_ACCENT_HI : VW_C_TEXT_DIM);
            draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 58, (int)y + 6,
                              (int)VW_CONTENT_W - 190, VW_C_TEXT, pl->name);
            char sub[64];
            snprintf(sub, sizeof sub, "%d track%s", pl->count, pl->count == 1 ? "" : "s");
            draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 58, (int)y + 29,
                      VW_C_TEXT_FAINT, sub);
            if (s_armed == i && a->time - s_armed_time < 3.f) {
                vw_tag(VW_CONTENT_X + VW_CONTENT_W - 118.f, y + 16.f, "PRESS SQUARE AGAIN",
                       VW_C_DANGER);
            }
            vw_icon(ICON_BACK, VW_CONTENT_X + VW_CONTENT_W - 10.f, y + 26.f, 9.f, VW_C_TEXT_FAINT);
        } else {
            // "New playlist" row
            if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, PL_ROW_H - 4.f, true);
            vw_round_rect(VW_CONTENT_X + 6.f, y + 6.f, 40.f, 40.f, 10.f, VW_C_ACCENT_BG);
            vw_icon(ICON_PLUS, VW_CONTENT_X + 26.f, y + 26.f, 20.f, VW_C_ACCENT);
            draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 58, (int)y + 15,
                      VW_C_ACCENT_HI, "New playlist");
        }
    }
    vw_scroll_indicator(VW_CONTENT_X + VW_CONTENT_W + 8.f, PL_LIST_Y,
                        (float)PL_VISIBLE * PL_ROW_H - 6.f, rows, PL_VISIBLE, first);
}

static void draw_playlist_detail(App *a) {
    VwPlaylist *pl = store_playlist_at(a->store, a->pl_open);
    if (!pl) {
        a->pl_open = -1;
        return;
    }
    char subtitle[128];
    snprintf(subtitle, sizeof subtitle, "%d track%s  -  Triangle on Now Playing adds tracks",
             pl->count, pl->count == 1 ? "" : "s");
    vw_heading(pl->name, subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W),
                    (int)VW_CONTENT_Y + 8, VW_C_TEXT_FAINT, "Square: remove  -  Circle: back");

    if (pl->count == 0) {
        vw_empty_state(ICON_PLAYLIST, "This playlist is empty",
                       "Play something, open the START menu and choose Add to playlist.",
                       VW_CONTENT_X, PL_LIST_Y, VW_CONTENT_W, 290.f);
        return;
    }

    int first = a->pl_item_scroll;
    if (first > pl->count - PL_VISIBLE) first = pl->count - PL_VISIBLE;
    if (first < 0) first = 0;

    for (int i = first; i < pl->count && i < first + PL_VISIBLE; ++i) {
        const VwEntry *e = &pl->items[i];
        float y = PL_LIST_Y + (float)(i - first) * PL_ROW_H;
        bool sel = a->pl_item_focus == i;
        if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, PL_ROW_H - 4.f, true);
        const char *art = e->art_url[0] ? e->art_url : e->path;
        if (e->kind == VW_ENTRY_LOCAL || (e->kind == VW_ENTRY_STREAM && e->art_url[0]))
            vw_row_art(VW_CONTENT_X + 6.f, y + 6.f, 40.f, art, art);
        else {
            vw_round_rect(VW_CONTENT_X + 6.f, y + 6.f, 40.f, 40.f, 10.f, VW_C_PANEL2);
            vw_icon(ICON_RADIO, VW_CONTENT_X + 26.f, y + 26.f, 20.f, VW_C_TEXT_FAINT);
        }
        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 58, (int)y + 6,
                          (int)VW_CONTENT_W - 190, VW_C_TEXT,
                          e->title[0] ? e->title : util_basename(e->path));
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 58, (int)y + 29,
                          (int)VW_CONTENT_W - 190, VW_C_TEXT_FAINT, e->artist);
        if (e->duration_ms > 0) {
            char d[16];
            util_format_time(d, sizeof d, e->duration_ms / 1000);
            draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL,
                            (int)(VW_CONTENT_X + VW_CONTENT_W - 22.f), (int)y + 19,
                            VW_C_TEXT_FAINT, d);
        }
    }
    vw_scroll_indicator(VW_CONTENT_X + VW_CONTENT_W + 8.f, PL_LIST_Y,
                        (float)PL_VISIBLE * PL_ROW_H - 6.f, pl->count, PL_VISIBLE, first);
}

void screen_playlists_draw(App *a) {
    if (a->pl_open >= 0 && a->store &&
        (a->pl_open < store_playlist_count(a->store))) {
        draw_playlist_detail(a);
        return;
    }
    if (a->pl_open >= 0) a->pl_open = -1;

    int count = a->store ? store_playlist_count(a->store) : 0;
    char subtitle[128];
    if (count == 0) util_copy(subtitle, sizeof subtitle, "Build your own collections");
    else snprintf(subtitle, sizeof subtitle, "%d playlist%s on this console", count,
                  count == 1 ? "" : "s");
    vw_heading("Playlists", subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);
    draw_playlist_list(a);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
void screen_playlists_input(App *a) {
    if (a->pl_open >= 0) {
        VwPlaylist *pl = store_playlist_at(a->store, a->pl_open);
        if (!pl) {
            a->pl_open = -1;
            return;
        }
        int *f = &a->pl_item_focus;
        if (*f >= pl->count) *f = pl->count - 1;
        if (*f < 0) *f = 0;
        if (a->in.repeated[VW_BTN_UP] && *f > 0) (*f)--;
        if (a->in.repeated[VW_BTN_DOWN] && *f < pl->count - 1) (*f)++;
        if (*f < a->pl_item_scroll) a->pl_item_scroll = *f;
        if (*f >= a->pl_item_scroll + PL_VISIBLE) a->pl_item_scroll = *f - PL_VISIBLE + 1;
        if (a->pl_item_scroll > pl->count - PL_VISIBLE) a->pl_item_scroll = pl->count - PL_VISIBLE;
        if (a->pl_item_scroll < 0) a->pl_item_scroll = 0;

        if (a->in.touch_pressed && a->in.touch_y >= PL_LIST_Y) {
            int row = a->pl_item_scroll + (int)((a->in.touch_y - PL_LIST_Y) / PL_ROW_H);
            if (row >= 0 && row < pl->count) {
                *f = row;
                a->in.pressed[VW_BTN_CONFIRM] = true;
            }
        }

        if (a->in.pressed[VW_BTN_CONFIRM] && pl->count > 0) {
            app_play_entry(a, &pl->items[*f], pl->items, pl->count, *f, pl->name);
            a->in.pressed[VW_BTN_CONFIRM] = false;
        }

        if (a->in.pressed[VW_BTN_SQUARE] && pl->count > 0) {
            char name[160];
            util_copy(name, sizeof name, pl->items[*f].title);
            store_playlist_remove(pl, *f);
            store_mark_dirty(a->store);
            app_toast(a, "Removed %s", name);
            if (*f >= pl->count && *f > 0) (*f)--;
            a->in.pressed[VW_BTN_SQUARE] = false;
        }

        if (a->in.pressed[VW_BTN_BACK]) {
            a->pl_open = -1;
            a->in.pressed[VW_BTN_BACK] = false;
        }
        return;
    }

    int count = a->store ? store_playlist_count(a->store) : 0;
    int rows = count > 0 ? list_rows(a) : 1;
    int *f = &a->focus[TAB_PLAYLISTS];
    if (*f >= rows) *f = rows - 1;
    if (*f < 0) *f = 0;
    if (a->in.repeated[VW_BTN_UP] && *f > 0) (*f)--;
    if (a->in.repeated[VW_BTN_DOWN] && *f < rows - 1) (*f)++;
    if (*f < a->scroll[TAB_PLAYLISTS]) a->scroll[TAB_PLAYLISTS] = *f;
    if (*f >= a->scroll[TAB_PLAYLISTS] + PL_VISIBLE)
        a->scroll[TAB_PLAYLISTS] = *f - PL_VISIBLE + 1;
    if (a->scroll[TAB_PLAYLISTS] < 0) a->scroll[TAB_PLAYLISTS] = 0;

    if (a->in.touch_pressed && a->in.touch_y >= PL_LIST_Y) {
        int row = a->scroll[TAB_PLAYLISTS] + (int)((a->in.touch_y - PL_LIST_Y) / PL_ROW_H);
        if (row >= 0 && row < rows) {
            *f = row;
            a->in.pressed[VW_BTN_CONFIRM] = true;
        }
    }

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        if (*f >= count) create_playlist(a);
        else {
            a->pl_open = *f;
            a->pl_item_focus = 0;
            a->pl_item_scroll = 0;
        }
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }

    if (a->in.pressed[VW_BTN_SQUARE] && *f < count) {
        if (s_armed == *f && a->time - s_armed_time < 3.f) {
            char name[64];
            VwPlaylist *pl = store_playlist_at(a->store, *f);
            util_copy(name, sizeof name, pl ? pl->name : "Playlist");
            store_playlist_delete(a->store, *f);
            store_mark_dirty(a->store);
            s_armed = -1;
            app_toast(a, "Deleted %s", name);
            if (*f >= store_playlist_count(a->store) && *f > 0) (*f)--;
        } else {
            s_armed = *f;
            s_armed_time = a->time;
            app_toast(a, "Press Square again to delete this playlist");
        }
        a->in.pressed[VW_BTN_SQUARE] = false;
    }
}

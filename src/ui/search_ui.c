#include "app.h"

#include "core/util.h"
#include "platform/platform.h"
#include "ui/artwork.h"
#include "ui/draw.h"
#include "ui/font.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SR_FIELD_Y 78.f
#define SR_LIST_Y  148.f
#define SR_ROW_H   54.f
#define SR_VISIBLE 6

static int online_count(App *a) { return a->search_list ? a->search_list->count : 0; }
static int total_rows(App *a) { return a->search_local_count + online_count(a); }

static void draw_field(App *a) {
    bool focused = a->focus[TAB_SEARCH] == 0;
    float x = VW_CONTENT_X, y = SR_FIELD_Y, w = 560.f, h = 46.f;
    vw_round_rect(x, y, w, h, 12.f, focused ? VW_RGBA(64, 140, 255, 26) : VW_C_PANEL);
    if (focused) vw_round_rect(x, y, 3.f, h, 1.5f, VW_C_ACCENT);
    vw_icon(ICON_SEARCH, x + 24.f, y + h * 0.5f, 18.f, focused ? VW_C_ACCENT_HI : VW_C_TEXT_FAINT);
    const char *q = a->search_query[0] ? a->search_query : "Search songs, artists, stations...";
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)x + 44, (int)y + 11, (int)w - 60,
                      a->search_query[0] ? VW_C_TEXT : VW_C_TEXT_FAINT, q);

    // Caret
    if (focused) {
        float caret_x = x + 44.f;
        if (a->search_query[0]) caret_x += (float)text_width(VW_FONT_MEDIUM, VW_TEXT_BODY,
                                                             a->search_query) + 2.f;
        if ((int)(a->time * 2.f) % 2 == 0) vw_rect(caret_x, y + 12.f, 2.f, h - 24.f, VW_C_ACCENT);
    }

    vw_round_rect(x + w + 12.f, y + 5.f, 106.f, h - 10.f, 10.f, VW_C_ACCENT_BG);
    vw_icon(ICON_SEARCH, x + w + 34.f, y + h * 0.5f, 15.f, VW_C_ACCENT_HI);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)x + w + 48, (int)y + 15, VW_C_ACCENT_HI,
              "Type");
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W),
                    (int)SR_FIELD_Y + 17, VW_C_TEXT_FAINT, "Square: clear");
}

static void draw_local_row(App *a, int row, float y) {
    int idx = row;
    if (idx < 0 || idx >= a->search_local_count) return;
    const VwTrack *t = library_track(a->library, a->search_local[idx]);
    if (!t) return;
    bool sel = a->focus[TAB_SEARCH] == row + 1;
    if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, SR_ROW_H - 4.f, true);
    vw_row_art(VW_CONTENT_X + 6.f, y + 5.f, 36.f, t->path, t->path);
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 56, (int)y + 4,
                      (int)VW_CONTENT_W - 190, VW_C_TEXT,
                      t->title[0] ? t->title : util_basename(t->path));
    char sub[300];
    if (t->artist[0] && t->album[0]) snprintf(sub, sizeof sub, "%s  -  %s", t->artist, t->album);
    else util_copy(sub, sizeof sub, t->artist[0] ? t->artist : t->album);
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 56, (int)y + 26,
                      (int)VW_CONTENT_W - 190, VW_C_TEXT_FAINT, sub);
    vw_tag(VW_CONTENT_X + VW_CONTENT_W - 76.f, y + 15.f, "DEVICE", VW_C_SUCCESS);
}

static void draw_online_row(App *a, int row, float y) {
    int idx = row - a->search_local_count;
    if (!a->search_list || idx < 0 || idx >= a->search_list->count) return;
    const VwOnlineItem *it = &a->search_list->items[idx];
    bool sel = a->focus[TAB_SEARCH] == row + 1;
    if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, SR_ROW_H - 4.f, true);
    if (it->art_url[0]) vw_row_art(VW_CONTENT_X + 6.f, y + 5.f, 36.f, it->art_url, it->art_url);
    else {
        vw_round_rect(VW_CONTENT_X + 6.f, y + 5.f, 36.f, 36.f, 9.f, VW_C_PANEL2);
        vw_icon(it->source == VW_SRC_RADIO ? ICON_RADIO : ICON_MUSIC, VW_CONTENT_X + 24.f,
                y + 23.f, 18.f, VW_C_TEXT_FAINT);
    }
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 56, (int)y + 4,
                      (int)VW_CONTENT_W - 190, VW_C_TEXT, it->title);
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 56, (int)y + 26,
                      (int)VW_CONTENT_W - 190, VW_C_TEXT_FAINT,
                      it->artist[0] ? it->artist : it->subtitle);
    const char *tag = it->source == VW_SRC_RADIO ? "RADIO" : "AUDIUS";
    vw_tag(VW_CONTENT_X + VW_CONTENT_W - 72.f, y + 15.f, tag,
           it->source == VW_SRC_RADIO ? VW_C_DANGER : VW_C_ACCENT);
}

void screen_search_draw(App *a) {
    char subtitle[160];
    if (!a->search_query[0]) util_copy(subtitle, sizeof subtitle,
                                       "Find music on this console and on the web");
    else if (a->search_loading) snprintf(subtitle, sizeof subtitle, "Searching for \"%s\"...",
                                         a->search_query);
    else snprintf(subtitle, sizeof subtitle, "%d local  -  %d online  -  \"%s\"",
                  a->search_local_count, online_count(a), a->search_query);
    vw_heading("Search", subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);
    draw_field(a);

    if (a->search_loading) {
        float spin = (float)fmod((double)(a->time * 3.2), 6.2831853);
        vw_arc(VW_CONTENT_X + 26.f, SR_LIST_Y + 40.f, 14.f, 3.5f, spin, spin + 4.2f, VW_C_ACCENT);
        draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 54, (int)SR_LIST_Y + 28,
                  VW_C_TEXT_DIM, "Searching device and online catalogues...");
        return;
    }

    if (!a->search_loaded) {
        vw_empty_state(ICON_SEARCH, "Search your music",
                       platform_network_connected()
                           ? "Press Cross on the field: your library, Audius and internet radio "
                             "are searched together."
                           : "You are offline, so only files on the console can be found.",
                       VW_CONTENT_X, SR_LIST_Y, VW_CONTENT_W, 290.f);
        return;
    }

    int rows = total_rows(a);
    if (rows == 0) {
        vw_empty_state(ICON_SEARCH, "No results",
                       "Try a shorter query, or check that Wi-Fi is connected.", VW_CONTENT_X,
                       SR_LIST_Y, VW_CONTENT_W, 290.f);
        return;
    }

    int first = a->search_scroll;
    if (first > rows - SR_VISIBLE) first = rows - SR_VISIBLE;
    if (first < 0) first = 0;

    // Group headers are drawn inline above the first row of each block.
    if (first == 0) {
        char hdr[64];
        snprintf(hdr, sizeof hdr, "On this console  (%d)", a->search_local_count);
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X, (int)SR_LIST_Y - 24, VW_C_TEXT_FAINT,
                  hdr);
    } else if (first >= a->search_local_count && a->search_local_count > 0) {
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X, (int)SR_LIST_Y - 24,
                  VW_C_TEXT_FAINT, "Online catalogue");
    }

    for (int row = first; row < rows && row < first + SR_VISIBLE; ++row) {
        float y = SR_LIST_Y + (float)(row - first) * SR_ROW_H;
        if (row < a->search_local_count) draw_local_row(a, row, y);
        else draw_online_row(a, row, y);
    }
    vw_scroll_indicator(VW_CONTENT_X + VW_CONTENT_W + 8.f, SR_LIST_Y,
                        (float)SR_VISIBLE * SR_ROW_H - 6.f, rows, SR_VISIBLE, first);
}

void screen_search_input(App *a) {
    int rows = total_rows(a);
    int *f = &a->focus[TAB_SEARCH];
    if (*f > rows) *f = rows;

    if (*f == 0) {
        if (a->in.repeated[VW_BTN_DOWN] && rows > 0) {
            *f = 1;
            a->in.repeated[VW_BTN_DOWN] = false;
        }
    } else {
        if (a->in.repeated[VW_BTN_UP]) {
            if (*f > 1) (*f)--;
            else *f = 0;
        }
        if (a->in.repeated[VW_BTN_DOWN] && *f < rows) (*f)++;
    }
    if (*f > 0) {
        if (*f - 1 < a->search_scroll) a->search_scroll = *f - 1;
        if (*f - 1 >= a->search_scroll + SR_VISIBLE) a->search_scroll = *f - SR_VISIBLE;
        if (a->search_scroll > rows - SR_VISIBLE) a->search_scroll = rows - SR_VISIBLE;
        if (a->search_scroll < 0) a->search_scroll = 0;
    }

    if (a->in.touch_pressed) {
        float ty = a->in.touch_y;
        if (ty >= SR_FIELD_Y && ty <= SR_FIELD_Y + 46.f) {
            *f = 0;
            a->in.pressed[VW_BTN_CONFIRM] = true;
        } else if (ty >= SR_LIST_Y) {
            int row = a->search_scroll + (int)((ty - SR_LIST_Y) / SR_ROW_H);
            if (row >= 0 && row < rows) {
                *f = row + 1;
                a->in.pressed[VW_BTN_CONFIRM] = true;
            }
        }
    }

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        a->in.pressed[VW_BTN_CONFIRM] = false;
        if (*f == 0) {
            app_open_input(a, INPUT_SEARCH, a->search_query);
        } else if (*f - 1 < a->search_local_count) {
            if (a->search_local_count > 0)
                app_play_library(a, a->search_local, a->search_local_count, *f - 1, "Search results");
        } else if (a->search_list) {
            app_play_online(a, a->search_list, *f - 1 - a->search_local_count);
        }
    }

    if (a->in.pressed[VW_BTN_SQUARE]) {
        a->search_query[0] = '\0';
        a->search_loaded = false;
        a->search_local_count = 0;
        free(a->search_local);
        a->search_local = NULL;
        if (a->search_list) online_list_clear(a->search_list);
        a->focus[TAB_SEARCH] = 0;
        a->in.pressed[VW_BTN_SQUARE] = false;
    }

    // START on the search tab opens the system keyboard too.
    if (a->in.pressed[VW_BTN_START]) {
        app_open_input(a, INPUT_SEARCH, a->search_query);
        a->in.pressed[VW_BTN_START] = false;
    }
}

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

#define LIB_CHIP_Y  76.f
#define LIB_LIST_Y  122.f
#define LIB_ROW_H   58.f
#define LIB_VISIBLE 6

static uint32_t s_rev = 0xFFFFFFFFu;
static int      s_view = -1, s_detail = -2;
static int      s_dl_count = 0;

static const char *kViews[4] = {"Songs", "Albums", "Artists", "Downloads"};
#define LIB_VIEW_COUNT 4

static bool needs_rebuild(App *a) {
    return s_rev != a->lib_revision || s_view != a->lib_view || s_detail != a->lib_detail;
}

static void rebuild(App *a) {
    if (a->lib_items) {
        free(a->lib_items);
        a->lib_items = NULL;
    }
    a->lib_item_count = 0;

    if (!a->library) {
        s_dl_count = 0;
        s_rev = a->lib_revision;
        s_view = a->lib_view;
        s_detail = a->lib_detail;
        return;
    }
    s_dl_count = library_download_count(a->library);
    if (a->lib_detail >= 0) {
        if (a->lib_view == 1) {
            const VwAlbum *al = library_album_at(a->library, a->lib_detail);
            if (al && al->count > 0) {
                a->lib_items = library_query_range(a->library, al->first, al->count);
                a->lib_item_count = a->lib_items ? al->count : 0;
            }
        } else if (a->lib_view == 2) {
            const VwArtist *ar = library_artist_at(a->library, a->lib_detail);
            if (ar && ar->count > 0) {
                a->lib_items = library_query_range(a->library, ar->first, ar->count);
                a->lib_item_count = a->lib_items ? ar->count : 0;
            }
        }
    } else if (a->lib_view == 0) {
        a->lib_items = library_query_all(a->library, &a->lib_item_count);
    } else if (a->lib_view == 3) {
        a->lib_items = library_query_downloads(a->library, &a->lib_item_count);
    }
    s_rev = a->lib_revision;
    s_view = a->lib_view;
    s_detail = a->lib_detail;
}

static int row_count(App *a) {
    if (!a->library) return 0;
    if (a->lib_detail >= 0) return a->lib_item_count;
    if (a->lib_view == 0 || a->lib_view == 3) return a->lib_item_count;
    if (a->lib_view == 1) return library_album_count(a->library);
    return library_artist_count(a->library);
}

static void set_view(App *a, int view) {
    a->lib_view = view;
    a->lib_detail = -1;
    a->focus[TAB_LIBRARY] = 1;
    a->scroll[TAB_LIBRARY] = 0;
    rebuild(a);
}

static void open_detail(App *a, int index) {
    a->lib_detail = index;
    a->focus[TAB_LIBRARY] = 1;
    a->scroll[TAB_LIBRARY] = 0;
    rebuild(a);
}

static void play_from(App *a, int row) {
    int idx = row - 1;
    if (idx < 0 || idx >= a->lib_item_count || !a->lib_items) return;
    const char *name = "Library";
    if (a->lib_detail >= 0 && a->lib_view == 1) {
        const VwAlbum *al = library_album_at(a->library, a->lib_detail);
        if (al) name = al->name;
    } else if (a->lib_detail >= 0 && a->lib_view == 2) {
        const VwArtist *ar = library_artist_at(a->library, a->lib_detail);
        if (ar) name = ar->name;
    }
    app_play_library(a, a->lib_items, a->lib_item_count, idx, name);
}

static void toggle_favorite(App *a, int row) {
    int idx = row - 1;
    if (idx < 0 || idx >= a->lib_item_count || !a->lib_items) return;
    const VwTrack *t = library_track(a->library, a->lib_items[idx]);
    if (!t) return;
    VwEntry e;
    app_entry_from_track(t, &e);
    bool now = store_toggle_favorite(a->store, &e);
    store_mark_dirty(a->store);
    library_set_favorite(a->library, a->lib_items[idx], now);
    app_toast(a, now ? "Added to favourites" : "Removed from favourites");
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
static void draw_chips(App *a) {
    float x = VW_CONTENT_X;
    int focus = a->focus[TAB_LIBRARY];
    for (int i = 0; i < LIB_VIEW_COUNT; ++i) {
        char label[48];
        int n = 0;
        if (i == 0) n = a->library ? library_count(a->library) : 0;
        else if (i == 1) n = a->library ? library_album_count(a->library) : 0;
        else if (i == 2) n = a->library ? library_artist_count(a->library) : 0;
        else n = s_dl_count;
        snprintf(label, sizeof label, "%s  %d", kViews[i], n);
        bool active = a->lib_view == i && a->lib_detail < 0;
        vw_chip(x, LIB_CHIP_Y, label, active, focus == 0 && active);
        x += vw_chip_width(label) + 10.f;
    }
    if (a->lib_detail >= 0) {
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W),
                        (int)LIB_CHIP_Y + 8, VW_C_TEXT_FAINT, "Circle: back");
    } else {
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W),
                        (int)LIB_CHIP_Y + 8, VW_C_TEXT_FAINT, "Square: favourite");
    }
}

static void draw_scanning(App *a) {
    float x = VW_CONTENT_X, y = LIB_LIST_Y + 40.f;
    vw_round_rect(x, y, VW_CONTENT_W, 150.f, 16.f, VW_C_PANEL);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_MED, (int)x + 24, (int)y + 22, VW_C_TEXT,
              "Scanning your console");
    char line[256];
    snprintf(line, sizeof line, "%d tracks found", a->scan_found);
    draw_text(VW_FONT_REGULAR, VW_TEXT_BODY, (int)x + 24, (int)y + 56, VW_C_TEXT_DIM, line);
    float t = (float)((int)(a->time * 8.f) % 100) / 100.f;
    vw_progress(x + 24.f, y + 92.f, VW_CONTENT_W - 48.f, 6.f, t);
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)x + 24, (int)y + 112,
                      (int)VW_CONTENT_W - 48, VW_C_TEXT_FAINT, a->scan_label);
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(x + VW_CONTENT_W - 24.f),
                    (int)y + 24.f, VW_C_TEXT_FAINT, "This can take a minute");
}

static void draw_track_row(App *a, int row, float y) {
    int idx = row - 1;
    if (!a->lib_items || idx < 0 || idx >= a->lib_item_count) return;
    const VwTrack *t = library_track(a->library, a->lib_items[idx]);
    if (!t) return;
    bool sel = a->focus[TAB_LIBRARY] == row;
    float x = VW_CONTENT_X;
    if (sel) vw_row_highlight(x, y, VW_CONTENT_W, LIB_ROW_H - 4.f, true);

    vw_row_art(x + 6.f, y + 4.f, 38.f, t->path, t->path);

    float tx = x + 56.f;
    if (a->settings.show_track_numbers && t->track_no > 0) {
        char num[16];
        snprintf(num, sizeof num, "%02d", t->track_no);
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)y + 16, VW_C_TEXT_FAINT, num);
    }
    tx += 34.f;

    bool fav = a->store && store_is_favorite(a->store, t->path);
    float right = 70.f;
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)tx, (int)y + 6,
                      (int)(VW_CONTENT_W - (tx - x) - right), fav ? VW_C_ACCENT_HI : VW_C_TEXT,
                      t->title[0] ? t->title : util_basename(t->path));
    char sub[300];
    if (t->artist[0] && t->album[0]) snprintf(sub, sizeof sub, "%s  -  %s", t->artist, t->album);
    else util_copy(sub, sizeof sub, t->artist[0] ? t->artist : t->album);
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)y + 31,
                      (int)(VW_CONTENT_W - (tx - x) - right), VW_C_TEXT_FAINT, sub);

    if (fav) vw_icon(ICON_HEART, x + VW_CONTENT_W - 26.f, y + 24.f, 15.f, VW_C_ACCENT);
    if (t->duration_ms > 0) {
        char d[16];
        util_format_time(d, sizeof d, t->duration_ms / 1000);
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(x + VW_CONTENT_W - 40.f),
                        (int)y + 16, VW_C_TEXT_FAINT, d);
    }
}

static void draw_album_row(App *a, int row, float y) {
    const VwAlbum *al = library_album_at(a->library, row - 1);
    if (!al) return;
    bool sel = a->focus[TAB_LIBRARY] == row;
    float x = VW_CONTENT_X;
    if (sel) vw_row_highlight(x, y, VW_CONTENT_W, LIB_ROW_H - 4.f, true);

    const VwTrack *first = al->count > 0 ? library_track(a->library, al->first) : NULL;
    const char *art = first ? first->path : "";
    vw_row_art(x + 6.f, y + 4.f, 38.f, art, art);

    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)x + 56, (int)y + 6,
                      (int)VW_CONTENT_W - 190, VW_C_TEXT, al->name);
    char sub[300];
    snprintf(sub, sizeof sub, "%s  -  %d track%s", al->artist, al->count, al->count == 1 ? "" : "s");
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)x + 56, (int)y + 31,
                      (int)VW_CONTENT_W - 190, VW_C_TEXT_FAINT, sub);
    vw_icon(ICON_BACK, x + VW_CONTENT_W - 22.f, y + 24.f, 12.f, VW_C_TEXT_FAINT);
}

static void draw_artist_row(App *a, int row, float y) {
    const VwArtist *ar = library_artist_at(a->library, row - 1);
    if (!ar) return;
    bool sel = a->focus[TAB_LIBRARY] == row;
    float x = VW_CONTENT_X;
    if (sel) vw_row_highlight(x, y, VW_CONTENT_W, LIB_ROW_H - 4.f, true);

    vw_circle(x + 26.f, y + 24.f, 19.f, VW_C_PANEL2);
    char initial[2] = {ar->name[0] ? ar->name[0] : '?', 0};
    draw_text_center(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)(x + 26.f), (int)(y + 11.f),
                     VW_C_TEXT_DIM, initial);

    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)x + 56, (int)y + 6,
                      (int)VW_CONTENT_W - 190, VW_C_TEXT, ar->name);
    char sub[64];
    snprintf(sub, sizeof sub, "%d track%s", ar->count, ar->count == 1 ? "" : "s");
    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)x + 56, (int)y + 31, VW_C_TEXT_FAINT, sub);
}

void screen_library_draw(App *a) {
    char subtitle[128];
    if (a->scan_running) util_copy(subtitle, sizeof subtitle, "Scanning every folder on your console...");
    else if (!a->library || library_count(a->library) == 0)
        util_copy(subtitle, sizeof subtitle, "No playable audio found on this console yet");
    else {
        int64_t total = library_total_duration_ms(a->library);
        char dur[32];
        util_format_time(dur, sizeof dur, (int)(total / 1000));
        snprintf(subtitle, sizeof subtitle, "%d tracks  -  %s  -  whole console",
                 library_count(a->library), dur);
    }
    vw_heading("Library", subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);

    if (needs_rebuild(a)) rebuild(a);
    draw_chips(a);

    if (a->scan_running) {
        draw_scanning(a);
        return;
    }
    if (!a->library || library_count(a->library) == 0) {
        vw_empty_state(ICON_DOWNLOAD, "No music yet",
                       "Copy MP3, FLAC, WAV, OGG or AIFF files anywhere on the card - ux0, "
                       "uma0, Downloads - then press Cross to scan the console.",
                       VW_CONTENT_X, LIB_LIST_Y, VW_CONTENT_W, 300.f);
        draw_text_center(VW_FONT_MEDIUM, VW_TEXT_BODY,
                         (int)(VW_CONTENT_X + VW_CONTENT_W * 0.5f), (int)LIB_LIST_Y + 190,
                         VW_C_ACCENT, "Press Cross to scan now");
        return;
    }

    if (a->lib_detail >= 0) {
        char title[300];
        if (a->lib_view == 1) {
            const VwAlbum *al = library_album_at(a->library, a->lib_detail);
            snprintf(title, sizeof title, "%s  -  %s", al ? al->name : "", al ? al->artist : "");
        } else {
            const VwArtist *ar = library_artist_at(a->library, a->lib_detail);
            util_copy(title, sizeof title, ar ? ar->name : "");
        }
        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X - 2, (int)LIB_LIST_Y - 28,
                          (int)VW_CONTENT_W - 100, VW_C_TEXT, title);
        vw_icon(ICON_BACK, VW_CONTENT_X + VW_CONTENT_W - 10.f, LIB_LIST_Y - 18.f, 12.f,
                VW_C_TEXT_FAINT);
    }

    int count = row_count(a);
    if (count == 0) {
        vw_empty_state(ICON_MUSIC, "Nothing here", "Try another view or rescan your library.",
                       VW_CONTENT_X, LIB_LIST_Y, VW_CONTENT_W, 300.f);
        return;
    }

    float y0 = a->lib_detail >= 0 ? LIB_LIST_Y + 16.f : LIB_LIST_Y;
    int first = a->scroll[TAB_LIBRARY];
    int visible = LIB_VISIBLE;
    if (first > count - visible) first = count - visible;
    if (first < 0) first = 0;

    for (int i = first; i < count && i < first + visible; ++i) {
        float y = y0 + (float)(i - first) * LIB_ROW_H;
        if (a->lib_view == 0 || a->lib_view == 3 || a->lib_detail >= 0)
            draw_track_row(a, i + 1, y);
        else if (a->lib_view == 1) draw_album_row(a, i + 1, y);
        else draw_artist_row(a, i + 1, y);
    }
    vw_scroll_indicator(VW_CONTENT_X + VW_CONTENT_W + 8.f, y0, (float)visible * LIB_ROW_H - 6.f,
                        count, visible, first);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
void screen_library_input(App *a) {
    if (needs_rebuild(a)) rebuild(a);

    if (!a->library || library_count(a->library) == 0) {
        if (a->in.pressed[VW_BTN_CONFIRM] && !a->scan_running) {
            app_start_scan(a);
            a->in.pressed[VW_BTN_CONFIRM] = false;
        }
        return;
    }
    if (a->scan_running) return;

    int count = row_count(a);
    int *f = &a->focus[TAB_LIBRARY];
    int *sc = &a->scroll[TAB_LIBRARY];
    if (*f > count) *f = count;
    if (*f < 0) *f = 0;

    if (a->in.repeated[VW_BTN_UP] && *f > 0) (*f)--;
    if (a->in.repeated[VW_BTN_DOWN] && *f < count) (*f)++;
    if (*f == 0) {
        if (a->in.repeated[VW_BTN_LEFT] && a->lib_view > 0) {
            set_view(a, a->lib_view - 1);
            a->in.repeated[VW_BTN_LEFT] = false;
        } else if (a->in.repeated[VW_BTN_RIGHT] && a->lib_view < LIB_VIEW_COUNT - 1) {
            set_view(a, a->lib_view + 1);
            a->in.repeated[VW_BTN_RIGHT] = false;
        }
    }
    if (*f > 0) {
        // Keep the focused row inside the window.
        int visible = LIB_VISIBLE;
        if (*f - 1 < *sc) *sc = *f - 1;
        if (*f - 1 >= *sc + visible) *sc = *f - visible;
        if (*sc > count - visible) *sc = count - visible;
        if (*sc < 0) *sc = 0;
    }

    // Touch
    if (a->in.touch_pressed) {
        float ty = a->in.touch_y;
        if (ty >= LIB_CHIP_Y && ty <= LIB_CHIP_Y + 32.f) {
            float x = VW_CONTENT_X;
            for (int i = 0; i < LIB_VIEW_COUNT; ++i) {
                char label[48];
                int n = i == 0 ? library_count(a->library)
                               : (i == 1 ? library_album_count(a->library)
                                         : (i == 2 ? library_artist_count(a->library)
                                                   : s_dl_count));
                snprintf(label, sizeof label, "%s  %d", kViews[i], n);
                float w = vw_chip_width(label);
                if (a->in.touch_x >= x && a->in.touch_x <= x + w) {
                    set_view(a, i);
                    break;
                }
                x += w + 10.f;
            }
        } else {
            float y0 = a->lib_detail >= 0 ? LIB_LIST_Y + 16.f : LIB_LIST_Y;
            int first = *sc;
            int row = (int)((ty - y0) / LIB_ROW_H);
            int idx = first + row;
            if (ty >= y0 && row >= 0 && row < LIB_VISIBLE && idx < count) {
                *f = idx + 1;
                a->in.pressed[VW_BTN_CONFIRM] = true;   // tap = select
            }
        }
    }

    if (a->in.pressed[VW_BTN_CONFIRM] && *f >= 1) {
        int row = *f;
        if (a->lib_detail >= 0 || a->lib_view == 0 || a->lib_view == 3) {
            play_from(a, row);
        } else {
            open_detail(a, row - 1);
        }
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }

    if (a->in.pressed[VW_BTN_SQUARE]) {
        if (a->lib_detail >= 0 || a->lib_view == 0 || a->lib_view == 3) {
            if (*f >= 1) toggle_favorite(a, *f);
        }
        a->in.pressed[VW_BTN_SQUARE] = false;
    }

    if (a->in.pressed[VW_BTN_BACK] && a->lib_detail >= 0) {
        a->lib_detail = -1;
        a->focus[TAB_LIBRARY] = 1;
        a->scroll[TAB_LIBRARY] = 0;
        rebuild(a);
        a->in.pressed[VW_BTN_BACK] = false;
    }
}

#include "app.h"

#include "core/fs.h"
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

#define HERO_X VW_CONTENT_X
#define HERO_Y 96.f
#define HERO_W VW_CONTENT_W
#define HERO_H 154.f

#define CARD_Y 266.f
#define CARD_H 78.f
#define CARD_GAP 12.f
#define CARD_W ((VW_CONTENT_W - CARD_GAP * 2.f) / 3.f)

#define RECENT_Y 354.f
#define RECENT_ROW 40.f
#define RECENT_ROWS 2

static int recent_rows(App *a) {
    int h = a->store ? store_history_count(a->store) : 0;
    return h < RECENT_ROWS ? h : RECENT_ROWS;
}

static int home_count(App *a) { return 4 + recent_rows(a); }

static const char *entry_art_key(const VwEntry *e) {
    if (e->art_url[0]) return e->art_url;
    return e->path;
}

static void draw_hero(App *a, bool focused) {
    vw_soft_shadow(HERO_X, HERO_Y, HERO_W, HERO_H, 18.f, 18.f, VW_RGBA(20, 70, 190, 90), 4);
    vw_round_rect_gradient(HERO_X, HERO_Y, HERO_W, HERO_H, 18.f, VW_RGB(17, 32, 62),
                           VW_RGB(9, 14, 26));
    vw_round_rect(HERO_X, HERO_Y, 3.f, HERO_H, 1.5f, VW_C_ACCENT);
    if (focused) vw_round_rect(HERO_X, HERO_Y, HERO_W, HERO_H, 18.f, VW_RGBA(64, 140, 255, 20));

    const VwPlayerItem *it = player_current_item(a->player);
    VwPlayerState st = player_state(a->player);

    if (it && it->url) {
        const char *key = it->art_url ? it->art_url : it->url;
        VwArt *art = artwork_request(key, key);
        float size = HERO_H - 32.f;
        vw_round_rect(HERO_X + 18.f, HERO_Y + 16.f, size, size, 12.f, VW_RGB(5, 8, 14));
        if (artwork_ready(art)) artwork_draw(art, HERO_X + 18.f, HERO_Y + 16.f, size, size);
        else vw_icon(ICON_MUSIC, HERO_X + 18.f + size * 0.5f, HERO_Y + 16.f + size * 0.5f, 44.f,
                     VW_RGBA(255, 255, 255, 40));

        float tx = HERO_X + 18.f + size + 22.f;
        float tw = HERO_X + HERO_W - tx - 24.f;
        draw_text(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)tx, (int)HERO_Y + 22, VW_C_ACCENT,
                  st == VW_PLAYER_PLAYING ? "NOW PLAYING"
                                         : (st == VW_PLAYER_PAUSED ? "PAUSED" : "READY"));
        const char *stream_title = player_stream_title(a->player);
        const char *title = (stream_title && stream_title[0]) ? stream_title
                                                              : (it->title ? it->title : "");
        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_MED, (int)tx, (int)HERO_Y + 44, (int)tw,
                          VW_C_TEXT, title);
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_BODY, (int)tx, (int)HERO_Y + 76, (int)tw,
                          VW_C_TEXT_DIM, it->artist ? it->artist : "");

        int64_t dur = player_duration_ms(a->player);
        int64_t pos = player_position_ms(a->player);
        float frac = (dur > 0 && !player_is_live(a->player)) ? (float)((double)pos / (double)dur)
                                                             : 0.f;
        vw_progress(tx, HERO_Y + 110, tw - 90.f, 5.f, frac);
        char a_txt[16], b_txt[16];
        util_format_time(a_txt, sizeof a_txt, (int)(pos / 1000));
        if (player_is_live(a->player)) util_copy(b_txt, sizeof b_txt, "LIVE");
        else util_format_time(b_txt, sizeof b_txt, (int)(dur / 1000));
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)(HERO_Y + 122), VW_C_TEXT_FAINT,
                  a_txt);
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(tx + tw - 90.f),
                        (int)(HERO_Y + 122), VW_C_TEXT_FAINT, b_txt);
        draw_text_right(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)(HERO_X + HERO_W - 22.f),
                        (int)(HERO_Y + 122), focused ? VW_C_TEXT : VW_C_TEXT_FAINT,
                        "Cross: Now Playing");
        return;
    }

    // Nothing playing: offer the resume point or the library.
    VwEntry resume;
    int    resume_pos = 0;
    bool   has_resume = a->store && store_get_resume(a->store, &resume, &resume_pos);
    if (has_resume && resume.kind == VW_ENTRY_LOCAL && !fs_exists(resume.path))
        has_resume = false;
    if (has_resume) {
        VwArt *art = artwork_request(entry_art_key(&resume), entry_art_key(&resume));
        float size = HERO_H - 32.f;
        vw_round_rect(HERO_X + 18.f, HERO_Y + 16.f, size, size, 12.f, VW_RGB(5, 8, 14));
        if (artwork_ready(art)) artwork_draw(art, HERO_X + 18.f, HERO_Y + 16.f, size, size);
        else vw_icon(ICON_MUSIC, HERO_X + 18.f + size * 0.5f, HERO_Y + 16.f + size * 0.5f, 44.f,
                     VW_RGBA(255, 255, 255, 40));
        float tx = HERO_X + 18.f + size + 22.f;
        float tw = HERO_X + HERO_W - tx - 24.f;
        draw_text(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)tx, (int)HERO_Y + 22, VW_C_ACCENT,
                  "CONTINUE LISTENING");
        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_MED, (int)tx, (int)HERO_Y + 44, (int)tw,
                          VW_C_TEXT, resume.title[0] ? resume.title : util_basename(resume.path));
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_BODY, (int)tx, (int)HERO_Y + 76, (int)tw,
                          VW_C_TEXT_DIM, resume.artist);
        char pos_txt[32];
        util_format_time(pos_txt, sizeof pos_txt, resume_pos / 1000);
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)HERO_Y + 110, VW_C_TEXT_FAINT,
                  pos_txt);
        draw_text_right(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)(HERO_X + HERO_W - 22.f),
                        (int)HERO_Y + 110, focused ? VW_C_TEXT : VW_C_TEXT_FAINT,
                        "Cross: resume");
        return;
    }

    // Empty state with a decorative waveform.
    for (int i = 0; i < 24; ++i) {
        float t = (float)i / 23.f;
        float h = 18.f + 62.f * (0.5f + 0.5f * (float)sin((double)(t * 9.4f + a->time * 1.6f)));
        vw_round_rect(HERO_X + 26.f + (float)i * 15.f, HERO_Y + HERO_H * 0.5f - h * 0.5f, 6.f, h,
                      3.f, VW_RGBA(64, 140, 255, (int)(40 + 90 * (1.f - t))));
    }
    draw_text(VW_FONT_MEDIUM, VW_TEXT_MED, (int)HERO_X + 26, (int)HERO_Y + 22, VW_C_TEXT,
              "Welcome to VitaWave");
    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)HERO_X + 26, (int)HERO_Y + 56,
              VW_C_TEXT_DIM, "Copy music to ux0:/music, then open the Library to scan it.");
    draw_text_right(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)(HERO_X + HERO_W - 22.f),
                    (int)(HERO_Y + HERO_H - 30.f), focused ? VW_C_TEXT : VW_C_TEXT_FAINT,
                    "Cross: open Library");
}

static void draw_stat_card(App *a, float x, VwIcon icon, const char *label, const char *value,
                           const char *hint, bool focused) {
    vw_card(x, CARD_Y, CARD_W, CARD_H, 14.f, focused);
    vw_round_rect(x + 16.f, CARD_Y + 18.f, 42.f, 42.f, 12.f,
                  focused ? VW_C_ACCENT_BG : VW_RGBA(255, 255, 255, 10));
    vw_icon(icon, x + 37.f, CARD_Y + 39.f, 21.f, focused ? VW_C_ACCENT_HI : VW_C_TEXT_DIM);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_MED, (int)x + 70, (int)CARD_Y + 16, VW_C_TEXT, value);
    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)x + 70, (int)CARD_Y + 46, VW_C_TEXT_DIM, label);
    if (focused)
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(x + CARD_W - 14.f),
                        (int)CARD_Y + 30, VW_C_TEXT_FAINT, hint);
    (void)a;
}

static void draw_recent(App *a) {
    if (!a->store) return;
    int count = store_history_count(a->store);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X, (int)RECENT_Y - 4, VW_C_TEXT,
              "Recently played");
    if (count == 0) {
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X, (int)RECENT_Y + 26,
                  VW_C_TEXT_FAINT, "Tracks you play will appear here.");
        return;
    }
    int focus = a->focus[TAB_HOME];
    int rows = recent_rows(a);
    for (int i = 0; i < count && i < rows; ++i) {
        const VwEntry *e = store_history_at(a->store, i);
        if (!e) continue;
        float y = RECENT_Y + 24.f + (float)i * RECENT_ROW;
        bool sel = focus == 4 + i;
        if (y + RECENT_ROW > VW_SCREEN_H - VW_MINI_BAR_H) break;
        vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, RECENT_ROW - 4.f, sel);
        vw_row_art(VW_CONTENT_X + 8.f, y + 3.f, 30.f, entry_art_key(e), entry_art_key(e));
        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 48, (int)y + 1,
                          (int)VW_CONTENT_W - 130, VW_C_TEXT,
                          e->title[0] ? e->title : util_basename(e->path));
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 48, (int)y + 19,
                          (int)VW_CONTENT_W - 130, VW_C_TEXT_FAINT, e->artist);
        if (e->kind == VW_ENTRY_STREAM)
            vw_tag(VW_CONTENT_X + VW_CONTENT_W - 62.f, y + 7.f, "STREAM", VW_C_ACCENT);
        else if (e->duration_ms > 0) {
            char t[16];
            util_format_time(t, sizeof t, e->duration_ms / 1000);
            draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W - 12.f),
                            (int)y + 8, VW_C_TEXT_FAINT, t);
        }
    }
}

void screen_home_draw(App *a) {
    char subtitle[96];
    // The scanner mutates the index on a worker; do not read it mid-scan.
    int count = (a->library && !a->scan_running) ? library_count(a->library) : 0;
    if (a->scan_running) util_copy(subtitle, sizeof subtitle, "Scanning your music folder...");
    else if (count > 0) snprintf(subtitle, sizeof subtitle, "%d tracks in your library", count);
    else util_copy(subtitle, sizeof subtitle, "Offline playback and legal online radio");

    vw_heading("Home", subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);

    int focus = a->focus[TAB_HOME];
    draw_hero(a, focus == 0);

    int favs = a->store ? store_favorite_count(a->store) : 0;
    char v[32];

    if (a->scan_running) util_copy(v, sizeof v, "...");
    else snprintf(v, sizeof v, "%d", count);
    draw_stat_card(a, VW_CONTENT_X, ICON_LIBRARY,
                   a->scan_running ? "Scanning your music" : "Tracks in library", v, "Open",
                   focus == 1);
    snprintf(v, sizeof v, "%d", favs);
    draw_stat_card(a, VW_CONTENT_X + CARD_W + CARD_GAP, ICON_HEART, "Favourites", v, "Open",
                   focus == 2);
    draw_stat_card(a, VW_CONTENT_X + (CARD_W + CARD_GAP) * 2.f, ICON_RADIO,
                   platform_network_connected() ? "Live radio stations" : "No network connection",
                   "Radio", "Listen", focus == 3);

    draw_recent(a);
}

static void home_touch(App *a) {
    if (!a->in.touch_pressed) return;
    float tx = a->in.touch_x, ty = a->in.touch_y;
    int *f = &a->focus[TAB_HOME];
    if (ty >= HERO_Y && ty <= HERO_Y + HERO_H && tx >= HERO_X && tx <= HERO_X + HERO_W) {
        *f = 0;
        a->in.pressed[VW_BTN_CONFIRM] = true;
        return;
    }
    if (ty >= CARD_Y && ty <= CARD_Y + CARD_H && tx >= VW_CONTENT_X) {
        int col = (int)((tx - VW_CONTENT_X) / (CARD_W + CARD_GAP));
        if (col < 0) col = 0;
        if (col > 2) col = 2;
        *f = 1 + col;
        a->in.pressed[VW_BTN_CONFIRM] = true;
        return;
    }
    if (ty >= RECENT_Y + 18.f && ty <= VW_SCREEN_H - VW_MINI_BAR_H) {
        int row = (int)((ty - (RECENT_Y + 24.f)) / RECENT_ROW);
        int count = recent_rows(a);
        if (row >= 0 && row < count) {
            *f = 4 + row;
            a->in.pressed[VW_BTN_CONFIRM] = true;
        }
    }
}

void screen_home_input(App *a) {
    int total = home_count(a);
    int *f = &a->focus[TAB_HOME];
    home_touch(a);
    if (*f >= total) *f = total - 1;
    if (*f < 0) *f = 0;
    if (a->in.repeated[VW_BTN_UP] || a->in.repeated[VW_BTN_LEFT]) (*f)--;
    if (a->in.repeated[VW_BTN_DOWN] || a->in.repeated[VW_BTN_RIGHT]) (*f)++;
    if (*f < 0) *f = 0;
    if (*f >= total) *f = total - 1;

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        int fv = *f;
        if (fv == 0) {
            if (player_current_item(a->player)) {
                a->overlay = OV_NOW_PLAYING;
                a->np_focus = 0;
            } else if (a->store) {
                VwEntry e;
                int pos = 0;
                if (store_get_resume(a->store, &e, &pos)) {
                    app_play_entry(a, &e, &e, 1, 0, "Continue");
                    player_seek_ms(a->player, pos);
                    store_clear_resume(a->store);
                } else {
                    a->tab = TAB_LIBRARY;
                }
            }
        } else if (fv == 1) {
            a->tab = TAB_LIBRARY;
        } else if (fv == 2) {
            a->tab = TAB_FAVORITES;
        } else if (fv == 3) {
            a->tab = TAB_ONLINE;
            if (!a->on_list || a->on_list->count == 0) app_online_load(a, ON_SECTION_RADIO, NULL);
        } else if (a->store) {
            int idx = fv - 4;
            int count = store_history_count(a->store);
            if (idx >= 0 && idx < count) {
                VwEntry *queue = (VwEntry *)calloc((size_t)count, sizeof *queue);
                if (queue) {
                    for (int i = 0; i < count; ++i) {
                        const VwEntry *e = store_history_at(a->store, i);
                        if (e) queue[i] = *e;
                    }
                    app_play_entry(a, &queue[idx], queue, count, idx, "Recently played");
                    free(queue);
                }
            }
        }
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }

    if (a->in.pressed[VW_BTN_SQUARE] && a->store) {
        if (store_history_count(a->store) > 0) {
            store_clear_history(a->store);
            store_mark_dirty(a->store);
            a->focus[TAB_HOME] = 0;
            app_toast(a, "Cleared recently played");
        }
        a->in.pressed[VW_BTN_SQUARE] = false;
    }
}

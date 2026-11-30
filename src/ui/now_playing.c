#include "app.h"

#include "core/util.h"
#include "ui/artwork.h"
#include "ui/draw.h"
#include "ui/font.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define NP_ART_X 58.f
#define NP_ART_Y 128.f
#define NP_ART_S 292.f
#define NP_COL_X 396.f
#define NP_COL_W 508.f

#define NP_CY 372.f
#define NP_PREV_X (NP_COL_X + 118.f)
#define NP_PLAY_X (NP_COL_X + 190.f)
#define NP_NEXT_X (NP_COL_X + 262.f)
#define NP_SHUFFLE_X (NP_COL_X + 34.f)
#define NP_REPEAT_X (NP_COL_X + 346.f)
#define NP_PLAY_R 34.f
#define NP_SIDE_R 22.f

static const char *kRepeatLabel[3] = {"Off", "All", "One"};

static const char *source_name(const VwPlayerItem *it) {
    if (!it) return "";
    if (it->kind == VW_ITEM_LOCAL) return "ON THIS DEVICE";
    const char *url = it->url ? it->url : "";
    if (strstr(url, "radio-browser")) return "INTERNET RADIO";
    if (strstr(url, "audius")) return "AUDIUS";
    if (strstr(url, "archive.org")) return "ARCHIVE.ORG";
    if (strstr(url, "jamendo")) return "JAMENDO";
    return "STREAM";
}

static void draw_background(App *a, const VwPlayerItem *it) {
    const char *key = it ? (it->art_url ? it->art_url : it->url) : NULL;
    if (key) {
        VwArt *art = artwork_request(key, key);
        if (artwork_ready(art)) {
            artwork_draw_dim(art, 0, 0, VW_SCREEN_W, VW_SCREEN_H, 0.82f);
        }
    }
    // Darkening gradient keeps the black/blue identity and text contrast.
    vw_rect_gradient(0, 0, VW_SCREEN_W, VW_SCREEN_H, VW_RGBA(4, 7, 13, 208),
                     VW_RGBA(0, 0, 0, 236));
    (void)a;
}

static void draw_artwork(const VwPlayerItem *it) {
    vw_soft_shadow(NP_ART_X, NP_ART_Y, NP_ART_S, NP_ART_S, 18.f, 26.f,
                   VW_RGBA(20, 70, 190, 120), 5);
    vw_round_rect(NP_ART_X, NP_ART_Y, NP_ART_S, NP_ART_S, 16.f, VW_RGB(8, 11, 17));
    if (!it) {
        vw_icon(ICON_MUSIC, NP_ART_X + NP_ART_S * 0.5f, NP_ART_Y + NP_ART_S * 0.5f, 90.f,
                VW_RGBA(255, 255, 255, 26));
        return;
    }
    const char *key = it->art_url ? it->art_url : it->url;
    VwArt *art = artwork_request(key, key);
    if (artwork_ready(art)) {
        artwork_draw(art, NP_ART_X, NP_ART_Y, NP_ART_S, NP_ART_S);
    } else {
        vw_icon(ICON_MUSIC, NP_ART_X + NP_ART_S * 0.5f, NP_ART_Y + NP_ART_S * 0.5f, 80.f,
                VW_RGBA(255, 255, 255, 26));
    }
}

static void draw_controls(App *a) {
    bool shuffle = player_get_shuffle(a->player);
    VwRepeatMode rep = player_get_repeat(a->player);
    VwPlayerState st = player_state(a->player);

    vw_icon(ICON_SHUFFLE, NP_SHUFFLE_X, NP_CY, 22.f,
            shuffle ? VW_C_ACCENT_HI : VW_C_TEXT_FAINT);
    vw_icon(ICON_PREV, NP_PREV_X, NP_CY, 26.f, VW_C_TEXT);
    if (st == VW_PLAYER_LOADING) {
        float spin = (float)fmod((double)(a->time * 4.0), 6.2831853);
        vw_arc(NP_PLAY_X, NP_CY, NP_PLAY_R - 4.f, 3.f, spin, spin + 4.6f, VW_C_TEXT);
        vw_circle(NP_PLAY_X, NP_CY, NP_PLAY_R, VW_C_ACCENT_LO);
        vw_arc(NP_PLAY_X, NP_CY, NP_PLAY_R - 5.f, 3.f, spin, spin + 4.6f, VW_C_TEXT);
    } else {
        vw_soft_shadow(NP_PLAY_X - NP_PLAY_R, NP_CY - NP_PLAY_R, NP_PLAY_R * 2.f,
                       NP_PLAY_R * 2.f, NP_PLAY_R, 18.f, VW_RGBA(64, 140, 255, 110), 4);
        vw_circle(NP_PLAY_X, NP_CY, NP_PLAY_R, VW_C_ACCENT);
        vw_icon(st == VW_PLAYER_PLAYING ? ICON_PAUSE : ICON_PLAY, NP_PLAY_X, NP_CY, 26.f,
                VW_C_BG);
    }
    vw_icon(ICON_NEXT, NP_NEXT_X, NP_CY, 26.f, VW_C_TEXT);
    vw_icon(rep == VW_REPEAT_ONE ? ICON_REPEAT_ONE : ICON_REPEAT, NP_REPEAT_X, NP_CY, 22.f,
            rep != VW_REPEAT_OFF ? VW_C_ACCENT_HI : VW_C_TEXT_FAINT);

    if (rep == VW_REPEAT_ONE) {
        draw_text_center(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)NP_REPEAT_X, (int)(NP_CY + 28.f),
                         VW_C_ACCENT, "one");
    } else if (rep == VW_REPEAT_ALL) {
        draw_text_center(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)NP_REPEAT_X, (int)(NP_CY + 28.f),
                         VW_C_ACCENT, "all");
    }
    if (shuffle)
        draw_text_center(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)NP_SHUFFLE_X, (int)(NP_CY + 28.f),
                         VW_C_ACCENT, "on");
}

void overlay_now_playing_draw(App *a) {
    const VwPlayerItem *it = player_current_item(a->player);
    draw_background(a, it);

    // Top bar
    vw_icon(ICON_BACK, 34.f, 34.f, 16.f, VW_C_TEXT_DIM);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)58, (int)26, VW_C_TEXT_DIM, "Now Playing");
    const char *qname = player_queue_name(a->player);
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_SCREEN_W - 28.f), (int)26,
                    VW_C_TEXT_FAINT, qname ? qname : "");

    draw_artwork(it);

    if (!it || !it->url) {
        draw_text(VW_FONT_MEDIUM, VW_TEXT_TITLE, (int)NP_COL_X, 190, VW_C_TEXT,
                  "Nothing playing");
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_BODY, (int)NP_COL_X, 236,
                          (int)NP_COL_W, VW_C_TEXT_DIM,
                          "Choose a track in your library, or browse internet radio in Online Music.");
        draw_text(VW_FONT_MEDIUM, VW_TEXT_SMALL, (int)NP_COL_X, 300, VW_C_ACCENT,
                  "Triangle: close  -  Library tab to start");
        return;
    }

    // Tags line
    vw_tag(NP_COL_X, 128.f, source_name(it), VW_C_ACCENT);
    bool live = player_is_live(a->player);
    if (live) vw_tag(NP_COL_X + 140.f, 128.f, "LIVE", VW_C_DANGER);

    // Titles
    const char *stream_title = player_stream_title(a->player);
    const char *title = (stream_title && stream_title[0]) ? stream_title
                                                          : (it->title ? it->title : "");
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_TITLE, (int)NP_COL_X, 162, (int)NP_COL_W, VW_C_TEXT,
                      title);
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_MED, (int)NP_COL_X, 208, (int)NP_COL_W,
                      VW_C_TEXT_DIM, it->artist ? it->artist : "");
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_BODY, (int)NP_COL_X, 242, (int)NP_COL_W,
                      VW_C_TEXT_FAINT, it->album ? it->album : "");

    VwPlayerState st = player_state(a->player);
    if (st == VW_PLAYER_ERROR) {
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)NP_COL_X, 272, (int)NP_COL_W,
                          VW_C_DANGER, player_error(a->player));
    }

    // Progress / live indicator
    float bar_w = NP_COL_W - 96.f;
    if (live) {
        vw_equalizer(NP_COL_X, 300.f, 40.f, 24.f, a->eq_phase, VW_C_ACCENT);
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)NP_COL_X + 52, 298, VW_C_TEXT_DIM,
                  "Live stream - seeking is not available");
        int64_t pos = player_position_ms(a->player);
        char t[24];
        util_format_time(t, sizeof t, (int)(pos / 1000));
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(NP_COL_X + NP_COL_W), 298,
                        VW_C_TEXT_FAINT, t);
    } else {
        int64_t dur = player_duration_ms(a->player);
        int64_t pos = player_position_ms(a->player);
        float frac = dur > 0 ? (float)((double)pos / (double)dur) : 0.f;
        vw_progress(NP_COL_X, 300.f, bar_w, 6.f, frac);
        char cur[24], total[24];
        util_format_time(cur, sizeof cur, (int)(pos / 1000));
        util_format_time(total, sizeof total, (int)(dur / 1000));
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)NP_COL_X, 314, VW_C_TEXT_DIM, cur);
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(NP_COL_X + bar_w), 314,
                        VW_C_TEXT_DIM, total);
        if (st == VW_PLAYER_LOADING) {
            draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(NP_COL_X + bar_w + 14.f), 314,
                      VW_C_ACCENT, "loading");
        }
    }

    draw_controls(a);

    // Volume row
    vw_icon(ICON_VOLUME, NP_COL_X + 10.f, 452.f, 20.f, VW_C_TEXT_DIM);
    vw_slider(NP_COL_X + 32.f, 446.f, 240.f, player_get_volume(a->player), false, true);
    char vol[16];
    snprintf(vol, sizeof vol, "%d%%", (int)(player_get_volume(a->player) * 100.f + 0.5f));
    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(NP_COL_X + 286.f), 448, VW_C_TEXT_FAINT, vol);

    // Hints
    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)NP_COL_X, 500, VW_C_TEXT_FAINT,
              "Left/Right: seek  -  Up/Down: volume  -  Cross: play  -  START: menu");
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_SCREEN_W - 28.f), 500,
                    VW_C_TEXT_FAINT, "Square: shuffle  -  Triangle: repeat");
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
void overlay_now_playing_input(App *a) {
    const VwPlayerItem *it = player_current_item(a->player);
    bool live = player_is_live(a->player);

    if (a->in.pressed[VW_BTN_BACK]) {
        a->overlay = OV_NONE;
        a->in.pressed[VW_BTN_BACK] = false;
        return;
    }
    if (a->in.pressed[VW_BTN_TRIANGLE]) {
        int r = (player_get_repeat(a->player) + 1) % 3;
        player_set_repeat(a->player, (VwRepeatMode)r);
        a->settings.repeat = r;
        settings_save(&a->settings);
        app_toast(a, "Repeat %s", kRepeatLabel[r]);
        a->in.pressed[VW_BTN_TRIANGLE] = false;
    }
    if (a->in.pressed[VW_BTN_START]) {
        a->overlay = OV_MENU;
        a->menu_focus = 0;
        a->in.pressed[VW_BTN_START] = false;
        return;
    }

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        player_toggle_pause(a->player);
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }
    if (a->in.pressed[VW_BTN_SQUARE]) {
        bool sh = !player_get_shuffle(a->player);
        player_set_shuffle(a->player, sh);
        a->settings.shuffle = sh;
        settings_save(&a->settings);
        app_toast(a, sh ? "Shuffle on" : "Shuffle off");
        a->in.pressed[VW_BTN_SQUARE] = false;
    }
    if (a->in.pressed[VW_BTN_L] && player_queue_count(a->player) > 0) {
        player_prev(a->player);
        a->in.pressed[VW_BTN_L] = false;
    }
    if (a->in.pressed[VW_BTN_R] && player_queue_count(a->player) > 0) {
        player_next(a->player);
        a->in.pressed[VW_BTN_R] = false;
    }

    if (!live) {
        if (a->in.repeated[VW_BTN_LEFT]) {
            player_seek_ms(a->player, player_position_ms(a->player) - 10000);
            a->in.repeated[VW_BTN_LEFT] = false;
        }
        if (a->in.repeated[VW_BTN_RIGHT]) {
            player_seek_ms(a->player, player_position_ms(a->player) + 10000);
            a->in.repeated[VW_BTN_RIGHT] = false;
        }
    }

    float vol = player_get_volume(a->player);
    bool vol_changed = false;
    if (a->in.repeated[VW_BTN_UP]) {
        vol = util_clampf(vol + 0.05f, 0.f, 1.f);
        vol_changed = true;
        a->in.repeated[VW_BTN_UP] = false;
    }
    if (a->in.repeated[VW_BTN_DOWN]) {
        vol = util_clampf(vol - 0.05f, 0.f, 1.f);
        vol_changed = true;
        a->in.repeated[VW_BTN_DOWN] = false;
    }
    if (vol_changed) {
        player_set_volume(a->player, vol);
        a->settings.volume = vol;
        settings_save(&a->settings);
    }

    if (a->in.touch_pressed) {
        float tx = a->in.touch_x, ty = a->in.touch_y;
        float bar_w = NP_COL_W - 96.f;
        if (fabsf(tx - NP_PLAY_X) < NP_PLAY_R && fabsf(ty - NP_CY) < NP_PLAY_R) {
            player_toggle_pause(a->player);
        } else if (fabsf(tx - NP_PREV_X) < 28.f && fabsf(ty - NP_CY) < 28.f) {
            player_prev(a->player);
        } else if (fabsf(tx - NP_NEXT_X) < 28.f && fabsf(ty - NP_CY) < 28.f) {
            player_next(a->player);
        } else if (fabsf(tx - NP_SHUFFLE_X) < 24.f && fabsf(ty - NP_CY) < 24.f) {
            bool sh = !player_get_shuffle(a->player);
            player_set_shuffle(a->player, sh);
            a->settings.shuffle = sh;
            settings_save(&a->settings);
            app_toast(a, sh ? "Shuffle on" : "Shuffle off");
        } else if (fabsf(tx - NP_REPEAT_X) < 24.f && fabsf(ty - NP_CY) < 24.f) {
            int r = (player_get_repeat(a->player) + 1) % 3;
            player_set_repeat(a->player, (VwRepeatMode)r);
            a->settings.repeat = r;
            settings_save(&a->settings);
            app_toast(a, "Repeat %s", kRepeatLabel[r]);
        } else if (ty >= 290.f && ty <= 330.f && tx >= NP_COL_X && tx <= NP_COL_X + bar_w && !live) {
            float frac = (tx - NP_COL_X) / bar_w;
            player_seek_ms(a->player, (int64_t)((double)frac * (double)player_duration_ms(a->player)));
        } else if (ty >= 440.f && ty <= 462.f && tx >= NP_COL_X + 32.f && tx <= NP_COL_X + 272.f) {
            float frac = util_clampf((tx - (NP_COL_X + 32.f)) / 240.f, 0.f, 1.f);
            player_set_volume(a->player, frac);
            a->settings.volume = frac;
            settings_save(&a->settings);
        } else if (ty < 60.f && tx < 70.f) {
            a->overlay = OV_NONE;
        } else if (it && ty < 60.f) {
            a->overlay = OV_MENU;
            a->menu_focus = 0;
        }
    }
}

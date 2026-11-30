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

static const char *kRepeatNames[3] = {"Off", "All", "One"};

// ---------------------------------------------------------------------------
// START playback menu
// ---------------------------------------------------------------------------
enum {
    MENU_SHUFFLE = 0,
    MENU_REPEAT,
    MENU_QUEUE,
    MENU_ADD_PLAYLIST,
    MENU_STOP,
    MENU_CLOSE,
    MENU_COUNT
};

#define MENU_X 520.f
#define MENU_Y 72.f
#define MENU_W 412.f
#define MENU_ROW 46.f
#define MENU_TOP (MENU_Y + 76.f)

static void menu_row(App *a, int index, const char *label, const char *value) {
    float y = MENU_TOP + (float)index * MENU_ROW;
    bool sel = a->menu_focus == index;
    if (sel) vw_round_rect(MENU_X + 14.f, y, MENU_W - 28.f, MENU_ROW - 6.f, 10.f,
                           VW_C_ACCENT_BG);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)MENU_X + 26, (int)y + 8, VW_C_TEXT, label);
    if (value && value[0]) {
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(MENU_X + MENU_W - 26.f),
                        (int)y + 12, sel ? VW_C_ACCENT_HI : VW_C_TEXT_FAINT, value);
    }
    if (sel) vw_round_rect(MENU_X + 14.f, y + 6.f, 3.f, MENU_ROW - 18.f, 1.5f, VW_C_ACCENT);
}

void overlay_menu_draw(App *a) {
    vw_rect(0, 0, VW_SCREEN_W, VW_SCREEN_H, VW_RGBA(0, 0, 0, 170));
    vw_round_rect_gradient(MENU_X, MENU_Y, MENU_W, 76.f + (float)MENU_COUNT * MENU_ROW + 20.f,
                           18.f, VW_RGB(16, 20, 30), VW_RGB(8, 10, 16));
    vw_round_rect(MENU_X, MENU_Y, MENU_W, 76.f + (float)MENU_COUNT * MENU_ROW + 20.f, 18.f,
                  VW_RGBA(64, 140, 255, 26));
    draw_text(VW_FONT_MEDIUM, VW_TEXT_MED, (int)MENU_X + 26, (int)MENU_Y + 22, VW_C_TEXT,
              "Playback");
    char sub[96];
    snprintf(sub, sizeof sub, "%d in queue", player_queue_count(a->player));
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(MENU_X + MENU_W - 26.f),
                    (int)MENU_Y + 28, VW_C_TEXT_FAINT, sub);
    vw_rect(MENU_X + 20.f, MENU_Y + 62.f, MENU_W - 40.f, 1.f, VW_RGBA(255, 255, 255, 18));

    menu_row(a, MENU_SHUFFLE, "Shuffle", player_get_shuffle(a->player) ? "On" : "Off");
    menu_row(a, MENU_REPEAT, "Repeat",
             kRepeatNames[util_clampi((int)player_get_repeat(a->player), 0, 2)]);
    menu_row(a, MENU_QUEUE, "View queue", "");
    menu_row(a, MENU_ADD_PLAYLIST, "Add to playlist", "");
    menu_row(a, MENU_STOP, "Stop playback", "");
    menu_row(a, MENU_CLOSE, "Close menu", "");

    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)MENU_X + 26,
              (int)(MENU_TOP + (float)MENU_COUNT * MENU_ROW + 6.f), VW_C_TEXT_FAINT,
              "Circle: close");
}

void overlay_menu_input(App *a) {
    if (a->in.pressed[VW_BTN_BACK] || a->in.pressed[VW_BTN_START]) {
        a->overlay = OV_NONE;
        a->in.pressed[VW_BTN_BACK] = false;
        a->in.pressed[VW_BTN_START] = false;
        return;
    }
    if (a->in.repeated[VW_BTN_UP] && a->menu_focus > 0) (a->menu_focus)--;
    if (a->in.repeated[VW_BTN_DOWN] && a->menu_focus < MENU_COUNT - 1) (a->menu_focus)++;

    if (a->in.touch_pressed) {
        int row = (int)((a->in.touch_y - MENU_TOP) / MENU_ROW);
        if (a->in.touch_x >= MENU_X + 14.f && a->in.touch_x <= MENU_X + MENU_W - 14.f &&
            row >= 0 && row < MENU_COUNT) {
            a->menu_focus = row;
            a->in.pressed[VW_BTN_CONFIRM] = true;
        }
    }

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        a->in.pressed[VW_BTN_CONFIRM] = false;
        switch (a->menu_focus) {
        case MENU_SHUFFLE: {
            bool sh = !player_get_shuffle(a->player);
            player_set_shuffle(a->player, sh);
            a->settings.shuffle = sh;
            settings_save(&a->settings);
            app_toast(a, sh ? "Shuffle on" : "Shuffle off");
            break;
        }
        case MENU_REPEAT: {
            int r = ((int)player_get_repeat(a->player) + 1) % 3;
            player_set_repeat(a->player, (VwRepeatMode)r);
            a->settings.repeat = r;
            settings_save(&a->settings);
            app_toast(a, "Repeat %s", kRepeatNames[r]);
            break;
        }
        case MENU_QUEUE:
            a->overlay = OV_QUEUE;
            a->queue_focus = util_clampi(player_current_index(a->player), 0,
                                        player_queue_count(a->player) - 1);
            break;
        case MENU_ADD_PLAYLIST:
            if (!player_current_item(a->player)) {
                app_toast(a, "Nothing is playing");
            } else if (store_playlist_count(a->store) == 0) {
                app_toast(a, "Create a playlist first (Playlists tab)");
            } else {
                a->overlay = OV_PLAYLIST_PICKER;
                a->picker_playlist = 0;
            }
            break;
        case MENU_STOP:
            player_stop(a->player);
            store_clear_resume(a->store);
            app_toast(a, "Playback stopped");
            a->overlay = OV_NONE;
            break;
        default: a->overlay = OV_NONE; break;
        }
    }
}

// ---------------------------------------------------------------------------
// Queue
// ---------------------------------------------------------------------------
#define Q_ROW_H   46.f
#define Q_VISIBLE 8

void overlay_queue_draw(App *a) {
    vw_rect(0, 0, VW_SCREEN_W, VW_SCREEN_H, VW_RGBA(3, 5, 9, 246));
    int count = player_queue_count(a->player);
    vw_heading("Queue", player_queue_name(a->player), VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W),
                    (int)VW_CONTENT_Y + 8, VW_C_TEXT_FAINT, "Cross: jump  -  Circle: back");

    if (count <= 0) {
        vw_empty_state(ICON_QUEUE, "Queue is empty", "Play an album, playlist or station first.",
                       VW_CONTENT_X, 108.f, VW_CONTENT_W, 300.f);
        return;
    }

    int first = a->queue_scroll;
    if (first > count - Q_VISIBLE) first = count - Q_VISIBLE;
    if (first < 0) first = 0;
    int current = player_current_index(a->player);

    for (int i = first; i < count && i < first + Q_VISIBLE; ++i) {
        const VwPlayerItem *it = player_item_at(a->player, i);
        if (!it) continue;
        float y = 108.f + (float)(i - first) * Q_ROW_H;
        bool sel = a->queue_focus == i;
        if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, Q_ROW_H - 4.f, true);
        if (i == current) vw_round_rect(VW_CONTENT_X + 6.f, y + 12.f, 3.f, 18.f, 1.5f, VW_C_ACCENT);
        char num[16];
        snprintf(num, sizeof num, "%02d", i + 1);
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 16, (int)y + 14,
                  i == current ? VW_C_ACCENT : VW_C_TEXT_FAINT, num);
        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 52, (int)y + 4,
                          (int)VW_CONTENT_W - 210, i == current ? VW_C_ACCENT_HI : VW_C_TEXT,
                          it->title ? it->title : "");
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 52, (int)y + 25,
                          (int)VW_CONTENT_W - 210, VW_C_TEXT_FAINT, it->artist ? it->artist : "");
        if (it->kind == VW_ITEM_STREAM)
            vw_tag(VW_CONTENT_X + VW_CONTENT_W - 70.f, y + 12.f, "STREAM", VW_C_ACCENT);
        else if (it->duration_ms > 0) {
            char d[16];
            util_format_time(d, sizeof d, it->duration_ms / 1000);
            draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL,
                            (int)(VW_CONTENT_X + VW_CONTENT_W - 14.f), (int)y + 14,
                            VW_C_TEXT_FAINT, d);
        }
    }
    vw_scroll_indicator(VW_CONTENT_X + VW_CONTENT_W + 8.f, 108.f,
                        (float)Q_VISIBLE * Q_ROW_H - 6.f, count, Q_VISIBLE, first);
}

void overlay_queue_input(App *a) {
    int count = player_queue_count(a->player);
    if (a->in.pressed[VW_BTN_BACK]) {
        a->overlay = OV_MENU;
        a->in.pressed[VW_BTN_BACK] = false;
        return;
    }
    if (count <= 0) return;
    int *f = &a->queue_focus;
    if (*f >= count) *f = count - 1;
    if (*f < 0) *f = 0;
    if (a->in.repeated[VW_BTN_UP] && *f > 0) (*f)--;
    if (a->in.repeated[VW_BTN_DOWN] && *f < count - 1) (*f)++;
    if (*f < a->queue_scroll) a->queue_scroll = *f;
    if (*f >= a->queue_scroll + Q_VISIBLE) a->queue_scroll = *f - Q_VISIBLE + 1;
    if (a->queue_scroll < 0) a->queue_scroll = 0;

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        player_set_queue_index(a->player, *f);
        player_play(a->player);
        a->overlay = OV_NOW_PLAYING;
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }
}

// ---------------------------------------------------------------------------
// Playlist picker
// ---------------------------------------------------------------------------
#define PK_X 300.f
#define PK_Y 118.f
#define PK_W 360.f
#define PK_ROW 46.f
#define PK_VISIBLE 6

void overlay_picker_draw(App *a) {
    vw_rect(0, 0, VW_SCREEN_W, VW_SCREEN_H, VW_RGBA(0, 0, 0, 190));
    int count = store_playlist_count(a->store);
    float h = 90.f + (float)(count > PK_VISIBLE ? PK_VISIBLE : count) * PK_ROW + 24.f;
    vw_round_rect_gradient(PK_X, PK_Y, PK_W, h, 16.f, VW_RGB(16, 20, 30), VW_RGB(8, 10, 16));
    draw_text(VW_FONT_MEDIUM, VW_TEXT_MED, (int)PK_X + 24, (int)PK_Y + 20, VW_C_TEXT,
              "Add to playlist");
    const VwPlayerItem *it = player_current_item(a->player);
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)PK_X + 24, (int)PK_Y + 52,
                      (int)PK_W - 48, VW_C_TEXT_FAINT, it && it->title ? it->title : "");

    int first = a->picker_playlist;
    if (first > count - PK_VISIBLE) first = count - PK_VISIBLE;
    if (first < 0) first = 0;
    for (int i = first; i < count && i < first + PK_VISIBLE; ++i) {
        const VwPlaylist *pl = store_playlist_at(a->store, i);
        if (!pl) continue;
        float y = PK_Y + 86.f + (float)(i - first) * PK_ROW;
        bool sel = a->picker_playlist == i;
        if (sel) vw_round_rect(PK_X + 14.f, y, PK_W - 28.f, PK_ROW - 6.f, 10.f, VW_C_ACCENT_BG);
        draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)PK_X + 26, (int)y + 8,
                          (int)PK_W - 110, VW_C_TEXT, pl->name);
        char sub[32];
        snprintf(sub, sizeof sub, "%d", pl->count);
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(PK_X + PK_W - 26.f),
                        (int)y + 12, VW_C_TEXT_FAINT, sub);
    }
    draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)PK_X + 24, (int)(PK_Y + h - 26.f),
              VW_C_TEXT_FAINT, "Cross: add  -  Circle: cancel");
}

void overlay_picker_input(App *a) {
    int count = store_playlist_count(a->store);
    if (a->in.pressed[VW_BTN_BACK]) {
        a->overlay = OV_MENU;
        a->in.pressed[VW_BTN_BACK] = false;
        return;
    }
    if (count <= 0) return;
    int *f = &a->picker_playlist;
    if (*f >= count) *f = count - 1;
    if (*f < 0) *f = 0;
    if (a->in.repeated[VW_BTN_UP] && *f > 0) (*f)--;
    if (a->in.repeated[VW_BTN_DOWN] && *f < count - 1) (*f)++;
    if (a->in.pressed[VW_BTN_CONFIRM]) {
        bool valid = false;
        VwEntry e = app_current_entry(a, &valid);
        if (valid) app_add_entry_to_playlist(a, &e);
        a->overlay = OV_NONE;
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }
}

// ---------------------------------------------------------------------------
// Quit confirmation
// ---------------------------------------------------------------------------
void overlay_quit_draw(App *a) {
    vw_rect(0, 0, VW_SCREEN_W, VW_SCREEN_H, VW_RGBA(0, 0, 0, 200));
    float w = 440.f, h = 200.f, x = (VW_SCREEN_W - w) * 0.5f, y = (VW_SCREEN_H - h) * 0.5f;
    vw_round_rect_gradient(x, y, w, h, 18.f, VW_RGB(18, 22, 32), VW_RGB(8, 10, 16));
    vw_round_rect(x, y, 3.f, h, 1.5f, VW_C_ACCENT);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_MED, (int)x + 28, (int)y + 26, VW_C_TEXT, "Quit VitaWave?");
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)x + 28, (int)y + 64, (int)w - 56,
                      VW_C_TEXT_DIM,
                      "Playback stops and your position is saved for next time.");
    for (int i = 0; i < 2; ++i) {
        float bxp = x + 28.f + (float)i * 192.f;
        bool sel = a->quit_focus == i;
        vw_round_rect(bxp, y + 118.f, 176.f, 52.f, 12.f,
                      sel ? (i == 1 ? VW_C_DANGER : VW_C_ACCENT) : VW_C_PANEL2);
        draw_text_center(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)(bxp + 88.f), (int)y + 134.f,
                         sel ? VW_C_BG : VW_C_TEXT, i == 0 ? "Cancel" : "Quit");
    }
}

void overlay_quit_input(App *a) {
    if (a->in.pressed[VW_BTN_BACK]) {
        a->overlay = OV_NONE;
        a->in.pressed[VW_BTN_BACK] = false;
        return;
    }
    if (a->in.repeated[VW_BTN_LEFT] || a->in.repeated[VW_BTN_RIGHT])
        a->quit_focus = a->quit_focus ? 0 : 1;
    if (a->in.touch_pressed) {
        float w = 440.f, h = 200.f, x = (VW_SCREEN_W - w) * 0.5f, y = (VW_SCREEN_H - h) * 0.5f;
        if (a->in.touch_y >= y + 118.f && a->in.touch_y <= y + 170.f) {
            float rel = a->in.touch_x - (x + 28.f);
            if (rel >= 0.f && rel <= 176.f) {
                a->quit_focus = 0;
                a->in.pressed[VW_BTN_CONFIRM] = true;
            } else if (rel > 192.f && rel <= 368.f) {
                a->quit_focus = 1;
                a->in.pressed[VW_BTN_CONFIRM] = true;
            }
        }
    }
    if (a->in.pressed[VW_BTN_CONFIRM]) {
        a->in.pressed[VW_BTN_CONFIRM] = false;
        if (a->quit_focus == 1) app_request_quit(a);
        else a->overlay = OV_NONE;
    }
}


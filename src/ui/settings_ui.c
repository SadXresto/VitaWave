#include "app.h"

#include "core/util.h"
#include "platform/platform.h"
#include "ui/draw.h"
#include "ui/font.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <stdio.h>
#include <string.h>

#define SET_TOP    118.f
#define SET_ROW_H  56.f
#define SET_ROWS   6

enum {
    SET_VOLUME = 0,
    SET_REPEAT,
    SET_SHUFFLE,
    SET_ARTWORK,
    SET_TRACK_NUMBERS,
    SET_SCAN_ON_START,
    SET_SCAN_NOW,
    SET_JAMENDO,
    SET_STREAM_URL,
    SET_NETWORK,
    SET_STORAGE,
    SET_ABOUT,
    SET_COUNT
};

static const char *kRepeatNames[3] = {"Off", "Repeat all", "Repeat one"};

typedef struct {
    float x, y, w;
    int   index;
} RowRect;

static RowRect row_rect(App *a, int index) {
    RowRect r;
    float gap = 16.f;
    float colw = (VW_CONTENT_W - gap) * 0.5f;
    int col = index / SET_ROWS;
    int row = index % SET_ROWS;
    r.x = VW_CONTENT_X + (float)col * (colw + gap);
    r.y = SET_TOP + (float)row * SET_ROW_H;
    r.w = colw;
    r.index = index;
    (void)a;
    return r;
}

static bool adjustable(int index) {
    return index <= SET_SCAN_ON_START;
}

static void sync_player(App *a) {
    player_set_volume(a->player, a->settings.volume);
    player_set_repeat(a->player, (VwRepeatMode)util_clampi(a->settings.repeat, 0, 2));
    player_set_shuffle(a->player, a->settings.shuffle);
}

static void adjust(App *a, int index, int dir) {
    switch (index) {
    case SET_VOLUME:
        a->settings.volume = util_clampf(a->settings.volume + (float)dir * 0.05f, 0.f, 1.f);
        break;
    case SET_REPEAT: {
        int r = (a->settings.repeat + dir) % 3;
        if (r < 0) r += 3;
        a->settings.repeat = r;
        break;
    }
    case SET_SHUFFLE: a->settings.shuffle = !a->settings.shuffle; break;
    case SET_ARTWORK: a->settings.artwork_quality = a->settings.artwork_quality ? 0 : 1; break;
    case SET_TRACK_NUMBERS: a->settings.show_track_numbers = !a->settings.show_track_numbers; break;
    case SET_SCAN_ON_START: a->settings.scan_on_start = !a->settings.scan_on_start; break;
    default: return;
    }
    sync_player(a);
    settings_save(&a->settings);
}

static void action(App *a, int index) {
    switch (index) {
    case SET_SCAN_NOW: app_start_scan(a); break;
    case SET_JAMENDO: app_open_input(a, INPUT_JAMENDO, a->settings.jamendo_client_id); break;
    case SET_STREAM_URL: app_open_input(a, INPUT_STREAM_URL, ""); break;
    default: break;
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
static void draw_row(App *a, int index, int focus) {
    RowRect r = row_rect(a, index);
    bool sel = index == focus;
    vw_round_rect(r.x, r.y, r.w, SET_ROW_H - 8.f, 12.f,
                  sel ? VW_RGBA(64, 140, 255, 22) : VW_C_PANEL);
    if (sel) vw_round_rect(r.x, r.y + 8.f, 3.f, SET_ROW_H - 24.f, 1.5f, VW_C_ACCENT);

    float tx = r.x + 16.f;
    float tw = r.w - 32.f;
    const char *label = "";
    char value[96] = "";

    switch (index) {
    case SET_VOLUME:
        label = "Volume";
        snprintf(value, sizeof value, "%d%%", (int)(a->settings.volume * 100.f + 0.5f));
        break;
    case SET_REPEAT: label = "Repeat"; util_copy(value, sizeof value, kRepeatNames[util_clampi(a->settings.repeat, 0, 2)]); break;
    case SET_SHUFFLE:
        label = "Shuffle";
        util_copy(value, sizeof value, a->settings.shuffle ? "On" : "Off");
        break;
    case SET_ARTWORK:
        label = "Artwork quality";
        util_copy(value, sizeof value, a->settings.artwork_quality ? "Large (480 px)" : "Small (150 px)");
        break;
    case SET_TRACK_NUMBERS:
        label = "Track numbers";
        util_copy(value, sizeof value, a->settings.show_track_numbers ? "Show" : "Hide");
        break;
    case SET_SCAN_ON_START:
        label = "Scan at startup";
        util_copy(value, sizeof value, a->settings.scan_on_start ? "On" : "Off");
        break;
    case SET_SCAN_NOW:
        label = "Rescan music folder";
        if (a->scan_running) snprintf(value, sizeof value, "Scanning... %d", a->scan_found);
        else value[0] = '\0';
        break;
    case SET_JAMENDO:
        label = "Jamendo client ID";
        util_copy(value, sizeof value, a->settings.jamendo_client_id[0] ? "Set" : "Not set");
        break;
    case SET_STREAM_URL:
        label = "Add stream URL";
        value[0] = '\0';
        break;
    case SET_NETWORK:
        label = "Network";
        util_copy(value, sizeof value, platform_network_connected() ? "Connected" : "Offline");
        break;
    case SET_STORAGE: {
        label = "Library";
        char dur[24];
        if (a->scan_running) {
            util_copy(value, sizeof value, "Scanning...");
        } else {
            int tracks = a->library ? library_count(a->library) : 0;
            int64_t total = a->library ? library_total_duration_ms(a->library) : 0;
            util_format_time(dur, sizeof dur, (int)(total / 1000));
            snprintf(value, sizeof value, "%d tracks, %s", tracks, dur);
        }
        break;
    }
    case SET_ABOUT:
        label = "About VitaWave";
        util_copy(value, sizeof value, "1.0.0");
        break;
    default: break;
    }

    draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)tx, (int)r.y + 8, VW_C_TEXT, label);

    // Second line: value, slider or hint.
    if (index == SET_VOLUME) {
        vw_slider(tx, r.y + 26.f, tw - 50.f, a->settings.volume, sel,
                  a->settings.volume > 0.f);
        // keep the percentage visible next to the slider
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(tx + tw), (int)r.y + 30,
                        VW_C_TEXT_DIM, value);
    } else if (index <= SET_SCAN_ON_START) {
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)r.y + 28, VW_C_TEXT_DIM, value);
        if (sel) {
            // Left/right chevrons mark a value that can be adjusted in place.
            vw_triangle(r.x + r.w - 26.f, r.y + 26.f, r.x + r.w - 26.f, r.y + 36.f,
                        r.x + r.w - 20.f, r.y + 31.f, VW_C_ACCENT);
            vw_triangle(r.x + r.w - 14.f, r.y + 26.f, r.x + r.w - 14.f, r.y + 36.f,
                        r.x + r.w - 20.f, r.y + 31.f, VW_C_ACCENT);
        }
    } else {
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)r.y + 28,
                          (int)tw - 20.f, VW_C_TEXT_DIM, value);
    }

    if (sel) {
        const char *hint = index == SET_VOLUME || index == SET_REPEAT ? "Left / Right adjusts"
                           : adjustable(index)                     ? "Left / Right toggles"
                                                                   : "Cross to open";
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(r.x + r.w - 12.f),
                        (int)r.y + 10, VW_C_ACCENT_HI, hint);
    }
}

void screen_settings_draw(App *a) {
    char subtitle[160];
    snprintf(subtitle, sizeof subtitle, "Version 1.0.0  -  %s  -  %s",
             platform_network_connected() ? "online" : "offline",
             platform_clock_valid() ? "clock OK for TLS" : "clock unchecked");
    vw_heading("Settings", subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);

    int focus = a->set_focus;
    for (int i = 0; i < SET_COUNT; ++i) draw_row(a, i, focus);

    if (!platform_clock_valid()) {
        draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X,
                          (int)(SET_TOP + SET_ROWS * SET_ROW_H + 8.f), (int)VW_CONTENT_W,
                          VW_C_WARN,
                          "Your clock looks wrong, so HTTPS certificates cannot be verified. "
                          "Set the date in Vita Settings.");
    }
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
void screen_settings_input(App *a) {
    int *f = &a->set_focus;
    if (*f < 0) *f = 0;
    if (*f >= SET_COUNT) *f = SET_COUNT - 1;

    if (a->in.repeated[VW_BTN_UP] && *f > 0) (*f)--;
    if (a->in.repeated[VW_BTN_DOWN] && *f < SET_COUNT - 1) (*f)++;

    if (a->in.repeated[VW_BTN_LEFT] && adjustable(*f)) adjust(a, *f, -1);
    if (a->in.repeated[VW_BTN_RIGHT] && adjustable(*f)) adjust(a, *f, +1);

    if (a->in.touch_pressed) {
        float ty = a->in.touch_y, tx = a->in.touch_x;
        for (int i = 0; i < SET_COUNT; ++i) {
            RowRect r = row_rect(a, i);
            if (tx >= r.x && tx <= r.x + r.w && ty >= r.y && ty <= r.y + SET_ROW_H - 8.f) {
                *f = i;
                if (adjustable(i)) {
                    // Tap left/right halves to adjust, middle to act.
                    float rel = (tx - r.x) / r.w;
                    if (rel < 0.25f) adjust(a, i, -1);
                    else if (rel > 0.75f) adjust(a, i, +1);
                    else action(a, i);
                } else {
                    action(a, i);
                }
                break;
            }
        }
    }

    if (a->in.pressed[VW_BTN_CONFIRM]) {
        if (adjustable(*f)) adjust(a, *f, +1);
        else action(a, *f);
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }

    // Circle is handled globally (back to Home).
    (void)0;
}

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

#define ON_CHIP_Y  76.f
#define ON_LIST_Y  124.f
#define ON_ROW_H   56.f
#define ON_VISIBLE 6

static const char *kSections[ON_SECTION_COUNT] = {"Radio", "Audius", "Archive.org", "Jamendo"};
static const char *kArchiveTopics[] = {"Jazz", "Classical", "Blues", "Rock",
                                       "Electronic", "Folk", "Piano", "Public domain"};
#define ARCHIVE_TOPIC_COUNT ((int)(sizeof kArchiveTopics / sizeof kArchiveTopics[0]))

static int  s_loaded_section = -1;

// ---------------------------------------------------------------------------
// Row model
// ---------------------------------------------------------------------------
static bool has_back_row(App *a) {
    if (a->on_section == ON_SECTION_RADIO) return a->on_radio_view == 1;
    if (a->on_section == ON_SECTION_ARCHIVE) return a->on_album_view > 0;
    if (a->on_section == ON_SECTION_JAMENDO) return a->settings.jamendo_client_id[0] != 0;
    return false;
}

static int on_row_count(App *a) {
    int back = has_back_row(a) ? 1 : 0;
    switch (a->on_section) {
    case ON_SECTION_RADIO:
        if (a->on_radio_view == 0) return radio_genre_count();
        return back + (a->on_list ? a->on_list->count : 0);
    case ON_SECTION_ARCHIVE:
        if (a->on_album_view == 0) return ARCHIVE_TOPIC_COUNT;
        return back + (a->on_list ? a->on_list->count : 0);
    case ON_SECTION_JAMENDO:
        if (!a->settings.jamendo_client_id[0]) return 0;
        return back + (a->on_list ? a->on_list->count : 0);
    default:
        return a->on_list ? a->on_list->count : 0;
    }
}

static void load_current(App *a) {
    switch (a->on_section) {
    case ON_SECTION_RADIO:
        if (a->on_radio_view == 1) app_online_load_genre(a, a->on_genre);
        else app_online_load(a, ON_SECTION_RADIO, NULL);
        break;
    case ON_SECTION_AUDIUS: app_online_load(a, ON_SECTION_AUDIUS, NULL); break;
    case ON_SECTION_ARCHIVE:
        app_online_load(a, ON_SECTION_ARCHIVE, a->on_query[0] ? a->on_query : "Jazz");
        break;
    case ON_SECTION_JAMENDO:
        app_online_load(a, ON_SECTION_JAMENDO, a->on_query[0] ? a->on_query : "chill");
        break;
    default: break;
    }
}

static void enter_section(App *a, int section) {
    if (section < 0) section = 0;
    if (section >= ON_SECTION_COUNT) section = ON_SECTION_COUNT - 1;
    a->on_section = section;
    a->on_focus = 0;
    a->on_scroll = 0;
    a->on_radio_view = section == ON_SECTION_RADIO ? 0 : a->on_radio_view;
    a->on_album_view = 0;
    if (section == ON_SECTION_RADIO) a->on_radio_view = 0;
    if (s_loaded_section != section) {
        s_loaded_section = section;
        a->on_query[0] = '\0';
        if (a->on_list) online_list_clear(a->on_list);
        load_current(a);
    }
}

static void activate(App *a, int row) {
    int back = has_back_row(a) ? 1 : 0;
    switch (a->on_section) {
    case ON_SECTION_RADIO:
        if (a->on_radio_view == 0) {
            if (row >= 0 && row < radio_genre_count()) {
                a->on_genre = row;
                a->on_radio_view = 1;
                a->on_focus = 1;
                a->on_scroll = 0;
                app_online_load_genre(a, row);
            }
        } else if (row == 0) {
            a->on_radio_view = 0;
            a->on_focus = 0;
            a->on_scroll = 0;
            app_online_load(a, ON_SECTION_RADIO, NULL);
        } else if (a->on_list) {
            int idx = row - back;
            if (idx >= 0 && idx < a->on_list->count) app_play_online(a, a->on_list, idx);
        }
        break;

    case ON_SECTION_AUDIUS:
        if (a->on_list && row >= 0 && row < a->on_list->count) app_play_online(a, a->on_list, row);
        break;

    case ON_SECTION_ARCHIVE:
        if (a->on_album_view == 0) {
            if (row >= 0 && row < ARCHIVE_TOPIC_COUNT) {
                util_copy(a->on_query, sizeof a->on_query, kArchiveTopics[row]);
                a->on_album_view = 1;
                a->on_focus = 1;
                a->on_scroll = 0;
                app_online_load(a, ON_SECTION_ARCHIVE, a->on_query);
            }
        } else if (row == 0) {
            if (a->on_album_view == 2) {
                a->on_album_view = 1;
                app_online_load(a, ON_SECTION_ARCHIVE, a->on_query);
            } else {
                a->on_album_view = 0;
            }
            a->on_focus = 1;
            a->on_scroll = 0;
        } else if (a->on_list) {
            int idx = row - back;
            if (idx >= 0 && idx < a->on_list->count) {
                if (a->on_album_view == 1) {
                    const char *ident = a->on_list->items[idx].id;
                    if (ident[0]) {
                        a->on_album_view = 2;
                        a->on_focus = 1;
                        a->on_scroll = 0;
                        app_online_load_album(a, ident);
                    }
                } else {
                    app_play_online(a, a->on_list, idx);
                }
            }
        }
        break;

    case ON_SECTION_JAMENDO:
        if (row == 0) {
            app_open_input(a, INPUT_ONLINE_QUERY, a->on_query);
        } else if (a->on_list) {
            int idx = row - back;
            if (idx >= 0 && idx < a->on_list->count) app_play_online(a, a->on_list, idx);
        }
        break;

    default: break;
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
static void draw_chips(App *a) {
    float x = VW_CONTENT_X;
    for (int i = 0; i < ON_SECTION_COUNT; ++i) {
        bool active = a->on_section == i;
        vw_chip(x, ON_CHIP_Y, kSections[i], active, a->on_focus == 0 && active);
        x += vw_chip_width(kSections[i]) + 10.f;
    }
    float right = VW_CONTENT_X + VW_CONTENT_W;
    if (platform_network_connected()) {
        vw_icon(ICON_WIFI, right - 8.f, ON_CHIP_Y + 15.f, 14.f, VW_C_SUCCESS);
        // Only advertise the shortcut when the chips leave room for it.
        if (x + 190.f < right - 26.f)
            draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(right - 22.f),
                            (int)ON_CHIP_Y + 6, VW_C_TEXT_FAINT, "Triangle: play a URL");
    } else {
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)right, (int)ON_CHIP_Y + 6, VW_C_WARN,
                        "Offline");
    }
}

static void draw_back_row(float y, const char *label) {
    vw_icon(ICON_BACK, VW_CONTENT_X + 14.f, y + 24.f, 14.f, VW_C_TEXT_DIM);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 32, (int)y + 14, VW_C_TEXT_DIM,
              label);
    vw_rect(VW_CONTENT_X, y + ON_ROW_H - 4.f, VW_CONTENT_W, 1.f, VW_RGBA(255, 255, 255, 12));
}

static void draw_genre_row(App *a, int row, float y) {
    bool sel = a->on_focus == row + 1;
    if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, ON_ROW_H - 4.f, true);
    vw_round_rect(VW_CONTENT_X + 8.f, y + 6.f, 40.f, 40.f, 12.f, VW_C_PANEL2);
    vw_icon(ICON_RADIO, VW_CONTENT_X + 28.f, y + 26.f, 20.f, sel ? VW_C_ACCENT_HI : VW_C_TEXT_DIM);
    draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 60, (int)y + 15, VW_C_TEXT,
              radio_genre_name(row));
    draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W - 16.f),
                    (int)y + 18, VW_C_TEXT_FAINT, "Stations");
    vw_icon(ICON_BACK, VW_CONTENT_X + VW_CONTENT_W - 34.f, y + 24.f, 8.f, VW_C_TEXT_FAINT);
}

static void draw_online_item(App *a, int row, float y, bool album_mode) {
    int back = has_back_row(a) ? 1 : 0;
    int idx = row - back;
    if (!a->on_list || idx < 0 || idx >= a->on_list->count) return;
    const VwOnlineItem *it = &a->on_list->items[idx];
    bool sel = a->on_focus == row + 1;
    if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, ON_ROW_H - 4.f, true);

    if (it->art_url[0]) {
        vw_row_art(VW_CONTENT_X + 6.f, y + 6.f, 40.f, it->art_url, it->art_url);
    } else {
        vw_round_rect(VW_CONTENT_X + 6.f, y + 6.f, 40.f, 40.f, 10.f, VW_C_PANEL2);
        vw_icon(it->source == VW_SRC_RADIO ? ICON_RADIO : ICON_MUSIC, VW_CONTENT_X + 26.f, y + 26.f,
                20.f, VW_C_TEXT_FAINT);
    }

    float tx = VW_CONTENT_X + 58.f;
    float tw = VW_CONTENT_W - 190.f;
    draw_text_clipped(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)tx, (int)y + 6, (int)tw, VW_C_TEXT,
                      it->title[0] ? it->title : it->id);

    char sub[384];
    if (it->artist[0] && it->subtitle[0]) snprintf(sub, sizeof sub, "%s  -  %s", it->artist,
                                                   it->subtitle);
    else util_copy(sub, sizeof sub, it->artist[0] ? it->artist : it->subtitle);
    draw_text_clipped(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)tx, (int)y + 29, (int)tw,
                      VW_C_TEXT_FAINT, sub);

    if (album_mode) {
        vw_tag(VW_CONTENT_X + VW_CONTENT_W - 74.f, y + 16.f, "ALBUM", VW_C_ACCENT);
        vw_icon(ICON_BACK, VW_CONTENT_X + VW_CONTENT_W - 16.f, y + 26.f, 8.f, VW_C_TEXT_FAINT);
    } else if (it->duration_ms > 0) {
        char d[16];
        util_format_time(d, sizeof d, it->duration_ms / 1000);
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)(VW_CONTENT_X + VW_CONTENT_W - 12.f),
                        (int)y + 19, VW_C_TEXT_FAINT, d);
    } else {
        vw_tag(VW_CONTENT_X + VW_CONTENT_W - 56.f, y + 16.f, "LIVE", VW_C_DANGER);
    }
}

static void draw_status(App *a) {
    float y = ON_LIST_Y + 10.f;
    if (!platform_network_connected()) {
        vw_empty_state(ICON_WIFI, "You are offline",
                       "Connect the PS Vita to Wi-Fi to browse radio and online music.",
                       VW_CONTENT_X, ON_LIST_Y, VW_CONTENT_W, 320.f);
        (void)y;
        return;
    }
    if (a->on_loading) {
        float spin = (float)fmod((double)(a->time * 3.2), 6.2831853);
        vw_arc(VW_CONTENT_X + 26.f, ON_LIST_Y + 46.f, 14.f, 3.5f, spin, spin + 4.2f, VW_C_ACCENT);
        draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 54, (int)ON_LIST_Y + 34,
                  VW_C_TEXT_DIM, "Connecting...");
        draw_text(VW_FONT_REGULAR, VW_TEXT_SMALL, (int)VW_CONTENT_X + 54, (int)ON_LIST_Y + 58,
                  VW_C_TEXT_FAINT, "Fetching the catalogue over HTTPS");
        return;
    }
    const VwOnlineList *l = a->on_list;
    if (l && !l->ok) {
        vw_empty_state(ICON_REFRESH, "Could not load this source",
                       l->error[0] ? l->error : "Try again in a moment.", VW_CONTENT_X,
                       ON_LIST_Y, VW_CONTENT_W, 300.f);
        draw_text_center(VW_FONT_MEDIUM, VW_TEXT_BODY,
                         (int)(VW_CONTENT_X + VW_CONTENT_W * 0.5f), (int)ON_LIST_Y + 190,
                         VW_C_ACCENT, "Press Square to retry");
        return;
    }
    if (l && l->count == 0) {
        vw_empty_state(ICON_SEARCH, "Nothing found", "Try a different search or source.",
                       VW_CONTENT_X, ON_LIST_Y, VW_CONTENT_W, 300.f);
        return;
    }
}

void screen_online_draw(App *a) {
    char subtitle[192];
    if (a->on_section == ON_SECTION_RADIO) {
        if (a->on_radio_view == 1)
            snprintf(subtitle, sizeof subtitle, "%s stations  -  Radio Browser",
                     radio_genre_name(a->on_genre));
        else
            util_copy(subtitle, sizeof subtitle,
                      "Live internet radio  -  10 genres  -  no account needed");
    } else if (a->on_section == ON_SECTION_AUDIUS) {
        util_copy(subtitle, sizeof subtitle, "Independent artists on Audius  -  free streaming");
    } else if (a->on_section == ON_SECTION_ARCHIVE) {
        if (a->on_album_view == 0)
            util_copy(subtitle, sizeof subtitle, "Public-domain concerts and albums from Archive.org");
        else if (a->on_album_view == 1)
            snprintf(subtitle, sizeof subtitle, "Albums matching \"%s\"  -  Archive.org", a->on_query);
        else
            util_copy(subtitle, sizeof subtitle, "Tracks  -  Circle to go back");
    } else {
        if (a->settings.jamendo_client_id[0])
            util_copy(subtitle, sizeof subtitle,
                      "Jamendo  -  Creative Commons music with your client ID");
        else
            util_copy(subtitle, sizeof subtitle, "Jamendo needs a free client ID");
    }
    vw_heading("Online Music", subtitle, VW_CONTENT_X, VW_CONTENT_Y, VW_CONTENT_W);
    draw_chips(a);

    // First visit: kick off the default request for this section.
    if (!a->on_loading && a->on_task == NULL && (!a->on_list || a->on_list->count == 0) &&
        s_loaded_section != a->on_section) {
        s_loaded_section = a->on_section;
        load_current(a);
    }

    if (a->on_loading || !platform_network_connected() || !a->on_list) {
        draw_status(a);
        return;
    }

    // Jamendo without a client ID: explain rather than fake results.
    if (a->on_section == ON_SECTION_JAMENDO && !a->settings.jamendo_client_id[0]) {
        vw_empty_state(ICON_SETTINGS, "Add your Jamendo client ID",
                       "Jamendo requires a free client ID. Create an app at devportal.jamendo.com "
                       "and paste the ID in Settings.",
                       VW_CONTENT_X, ON_LIST_Y, VW_CONTENT_W, 300.f);
        draw_text_center(VW_FONT_MEDIUM, VW_TEXT_BODY,
                         (int)(VW_CONTENT_X + VW_CONTENT_W * 0.5f), (int)ON_LIST_Y + 200,
                         VW_C_ACCENT, "Cross: open Settings");
        return;
    }

    int count = on_row_count(a);
    if (count <= 0) {
        draw_status(a);
        return;
    }

    int first = a->on_scroll;
    if (first > count - ON_VISIBLE) first = count - ON_VISIBLE;
    if (first < 0) first = 0;
    int back = has_back_row(a) ? 1 : 0;

    for (int row = first; row < count && row < first + ON_VISIBLE; ++row) {
        float y = ON_LIST_Y + (float)(row - first) * ON_ROW_H;
        if (back && row == 0) {
            if (a->on_section == ON_SECTION_RADIO) draw_back_row(y, "All genres");
            else if (a->on_section == ON_SECTION_ARCHIVE)
                draw_back_row(y, a->on_album_view == 2 ? "Back to albums" : "All topics");
            else draw_back_row(y, "Search Jamendo");
            continue;
        }
        if (a->on_section == ON_SECTION_RADIO && a->on_radio_view == 0) {
            draw_genre_row(a, row, y);
        } else if (a->on_section == ON_SECTION_ARCHIVE && a->on_album_view == 0) {
            bool sel = a->on_focus == row + 1;
            if (sel) vw_row_highlight(VW_CONTENT_X, y, VW_CONTENT_W, ON_ROW_H - 4.f, true);
            vw_round_rect(VW_CONTENT_X + 8.f, y + 6.f, 40.f, 40.f, 12.f, VW_C_PANEL2);
            vw_icon(ICON_LIBRARY, VW_CONTENT_X + 28.f, y + 26.f, 20.f,
                    sel ? VW_C_ACCENT_HI : VW_C_TEXT_DIM);
            draw_text(VW_FONT_MEDIUM, VW_TEXT_BODY, (int)VW_CONTENT_X + 60, (int)y + 15,
                      VW_C_TEXT, kArchiveTopics[row]);
            draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL,
                            (int)(VW_CONTENT_X + VW_CONTENT_W - 16.f), (int)y + 18,
                            VW_C_TEXT_FAINT, "Browse");
        } else {
            draw_online_item(a, row, y, a->on_section == ON_SECTION_ARCHIVE && a->on_album_view == 1);
        }
    }
    vw_scroll_indicator(VW_CONTENT_X + VW_CONTENT_W + 8.f, ON_LIST_Y,
                        (float)ON_VISIBLE * ON_ROW_H - 6.f, count, ON_VISIBLE, first);

    if (a->on_loading && a->on_list->count > 0) {
        draw_text_right(VW_FONT_REGULAR, VW_TEXT_SMALL,
                        (int)(VW_CONTENT_X + VW_CONTENT_W - 12.f), (int)ON_LIST_Y - 20.f,
                        VW_C_ACCENT, "Refreshing...");
    }
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
void screen_online_input(App *a) {
    // Triangle plays any stream URL, from any section, without leaving the tab.
    if (a->in.pressed[VW_BTN_TRIANGLE]) {
        a->in.pressed[VW_BTN_TRIANGLE] = false;
        app_open_input(a, INPUT_STREAM_URL, a->on_query);
        return;
    }

    // Section chips: Left/Right at focus 0, Down enters the list.
    if (a->on_focus == 0) {
        if (a->in.repeated[VW_BTN_LEFT] && a->on_section > 0) {
            enter_section(a, a->on_section - 1);
            return;
        }
        if (a->in.repeated[VW_BTN_RIGHT] && a->on_section < ON_SECTION_COUNT - 1) {
            enter_section(a, a->on_section + 1);
            return;
        }
        if (a->in.repeated[VW_BTN_DOWN]) {
            a->on_focus = 1;
            a->in.repeated[VW_BTN_DOWN] = false;
            if (s_loaded_section != a->on_section) {
                s_loaded_section = a->on_section;
                load_current(a);
            }
        }
        if (a->in.pressed[VW_BTN_CONFIRM]) {
            a->on_focus = 1;
            if (s_loaded_section != a->on_section) {
                s_loaded_section = a->on_section;
                load_current(a);
            }
            a->in.pressed[VW_BTN_CONFIRM] = false;
        }
        return;
    }

    int count = on_row_count(a);
    if (a->on_focus > count) a->on_focus = count;
    if (a->in.repeated[VW_BTN_UP]) {
        if (a->on_focus > 1) {
            (a->on_focus)--;
            a->in.repeated[VW_BTN_UP] = false;
        } else {
            a->on_focus = 0;   // back to the chips
            return;
        }
    }
    if (a->in.repeated[VW_BTN_DOWN] && a->on_focus < count) (a->on_focus)++;

    if (a->on_focus > 0) {
        if (a->on_focus - 1 < a->on_scroll) a->on_scroll = a->on_focus - 1;
        if (a->on_focus - 1 >= a->on_scroll + ON_VISIBLE) a->on_scroll = a->on_focus - ON_VISIBLE;
        if (a->on_scroll > count - ON_VISIBLE) a->on_scroll = count - ON_VISIBLE;
        if (a->on_scroll < 0) a->on_scroll = 0;
    }

    // Touch: chips then rows.
    if (a->in.touch_pressed) {
        float ty = a->in.touch_y;
        if (ty >= ON_CHIP_Y && ty <= ON_CHIP_Y + 32.f) {
            float x = VW_CONTENT_X;
            for (int i = 0; i < ON_SECTION_COUNT; ++i) {
                float w = vw_chip_width(kSections[i]);
                if (a->in.touch_x >= x && a->in.touch_x <= x + w) {
                    enter_section(a, i);
                    break;
                }
                x += w + 10.f;
            }
        } else if (ty >= ON_LIST_Y) {
            int row = a->on_scroll + (int)((ty - ON_LIST_Y) / ON_ROW_H);
            if (row >= 0 && row < count) {
                a->on_focus = row + 1;
                a->in.pressed[VW_BTN_CONFIRM] = true;
            }
        }
    }

    if (a->in.pressed[VW_BTN_CONFIRM] && a->on_focus >= 1) {
        if (a->on_section == ON_SECTION_JAMENDO && !a->settings.jamendo_client_id[0]) {
            a->tab = TAB_SETTINGS;
            a->set_focus = 7;
        } else {
            activate(a, a->on_focus - 1);
        }
        a->in.pressed[VW_BTN_CONFIRM] = false;
    }

    if (a->in.pressed[VW_BTN_SQUARE]) {
        a->in.pressed[VW_BTN_SQUARE] = false;
        if (a->on_section == ON_SECTION_JAMENDO) {
            app_open_input(a, INPUT_ONLINE_QUERY, a->on_query);
        } else if (a->on_section == ON_SECTION_ARCHIVE && a->on_album_view == 0) {
            app_toast(a, "Pick a topic to browse albums");
        } else {
            load_current(a);
            app_toast(a, "Refreshing...");
        }
    }

    // Circle steps out of a drill-down before it leaves the tab.
    if (a->in.pressed[VW_BTN_BACK]) {
        if (a->on_section == ON_SECTION_RADIO && a->on_radio_view == 1) {
            a->on_radio_view = 0;
            a->on_focus = 0;
            a->on_scroll = 0;
            load_current(a);
            a->in.pressed[VW_BTN_BACK] = false;
        } else if (a->on_section == ON_SECTION_ARCHIVE && a->on_album_view > 0) {
            a->on_album_view--;
            a->on_focus = 1;
            a->on_scroll = 0;
            if (a->on_album_view == 0) {
                a->on_focus = 0;
            } else {
                app_online_load(a, ON_SECTION_ARCHIVE, a->on_query);
            }
            a->in.pressed[VW_BTN_BACK] = false;
        } else if (a->on_section != ON_SECTION_RADIO) {
            a->on_focus = 0;
        }
    }
}

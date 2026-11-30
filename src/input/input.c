#include "input/input.h"

#include "core/log.h"

#include <math.h>
#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/touch.h>

#define REPEAT_DELAY 0.34f
#define REPEAT_RATE 0.075f
#define STICK_DEADZONE 0.34f
#define STICK_NAV_THRESHOLD 0.62f

static unsigned s_prev_buttons = 0;
static bool     s_touch_was_active = false;

void input_init(void) {
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    int rc = sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    if (rc < 0) LOGW("touch sampling unavailable: 0x%08X", (unsigned)rc);
}

void input_shutdown(void) {
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_STOP);
}

static bool stick_dir(float nx, float ny, VwButton b, bool *down) {
    switch (b) {
        case VW_BTN_LEFT: *down = nx <= -STICK_NAV_THRESHOLD; break;
        case VW_BTN_RIGHT: *down = nx >= STICK_NAV_THRESHOLD; break;
        case VW_BTN_UP: *down = ny <= -STICK_NAV_THRESHOLD; break;
        case VW_BTN_DOWN: *down = ny >= STICK_NAV_THRESHOLD; break;
        default: *down = false; break;
    }
    return *down;
}

void input_update(VwInput *in, float dt) {
    if (dt <= 0.f) dt = 1.f / 60.f;
    SceCtrlData pad;
    memset(&pad, 0, sizeof pad);
    sceCtrlPeekBufferPositive(0, &pad, 1);

    float raw_x = ((float)pad.lx - 128.f) / 127.f;
    float raw_y = ((float)pad.ly - 128.f) / 127.f;
    float mag = sqrtf(raw_x * raw_x + raw_y * raw_y);
    if (mag < STICK_DEADZONE) {
        in->nav_x = 0.f;
        in->nav_y = 0.f;
    } else {
        float scaled = (mag - STICK_DEADZONE) / (1.f - STICK_DEADZONE);
        if (scaled > 1.f) scaled = 1.f;
        in->nav_x = (raw_x / mag) * scaled;
        in->nav_y = (raw_y / mag) * scaled;
    }

    struct {
        VwButton btn;
        unsigned mask;
    } map[] = {
        {VW_BTN_UP, SCE_CTRL_UP},         {VW_BTN_DOWN, SCE_CTRL_DOWN},
        {VW_BTN_LEFT, SCE_CTRL_LEFT},     {VW_BTN_RIGHT, SCE_CTRL_RIGHT},
        {VW_BTN_CONFIRM, SCE_CTRL_CROSS}, {VW_BTN_BACK, SCE_CTRL_CIRCLE},
        {VW_BTN_SQUARE, SCE_CTRL_SQUARE}, {VW_BTN_TRIANGLE, SCE_CTRL_TRIANGLE},
        {VW_BTN_L, SCE_CTRL_LTRIGGER},    {VW_BTN_R, SCE_CTRL_RTRIGGER},
        {VW_BTN_START, SCE_CTRL_START},   {VW_BTN_SELECT, SCE_CTRL_SELECT},
    };

    for (int i = 0; i < VW_BTN_COUNT; ++i) {
        in->down[i] = false;
        in->pressed[i] = false;
        in->repeated[i] = false;
    }

    for (size_t i = 0; i < sizeof map / sizeof map[0]; ++i) {
        VwButton b = map[i].btn;
        bool down = (pad.buttons & map[i].mask) != 0;
        bool stick = false;
        if (!down) stick_dir(in->nav_x, in->nav_y, b, &stick);
        down = down || stick;
        bool was = in->down[b];
        in->down[b] = down;
        if (down && !was) {
            in->pressed[b] = true;
            in->repeated[b] = true;
            in->held_time[b] = 0.f;
        } else if (down) {
            in->held_time[b] += dt;
            float t = in->held_time[b] - REPEAT_DELAY;
            if (t >= 0.f) {
                static const float tick = REPEAT_RATE;
                int before = (int)((t - dt) / tick);
                int now = (int)(t / tick);
                if (now > before) in->repeated[b] = true;
            }
        } else {
            in->held_time[b] = 0.f;
        }
    }
    s_prev_buttons = pad.buttons;

    SceTouchData touch;
    memset(&touch, 0, sizeof touch);
    int reports = sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
    bool active = reports > 0 && touch.reportNum > 0;
    float tx = in->touch_x, ty = in->touch_y;
    if (active) {
        // Front panel reports 1920x1088; the display is 960x544.
        tx = (float)touch.report[0].x * 0.5f;
        ty = (float)touch.report[0].y * 0.5f;
    }
    in->touch_dx = tx - in->touch_x;
    in->touch_dy = ty - in->touch_y;
    in->touch_x = tx;
    in->touch_y = ty;
    in->touch_active = active;
    in->touch_pressed = active && !s_touch_was_active;
    in->touch_released = !active && s_touch_was_active;
    if (in->touch_pressed) {
        in->touch_start_x = tx;
        in->touch_start_y = ty;
    }
    s_touch_was_active = active;
}

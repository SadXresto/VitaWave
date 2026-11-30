// VitaWave - physical controls + front touchscreen, with menu repeats
#ifndef VW_INPUT_H
#define VW_INPUT_H

#include <stdbool.h>

typedef enum {
    VW_BTN_UP = 0,
    VW_BTN_DOWN,
    VW_BTN_LEFT,
    VW_BTN_RIGHT,
    VW_BTN_CONFIRM,   // Cross
    VW_BTN_BACK,      // Circle
    VW_BTN_SQUARE,
    VW_BTN_TRIANGLE,
    VW_BTN_L,
    VW_BTN_R,
    VW_BTN_START,
    VW_BTN_SELECT,
    VW_BTN_COUNT
} VwButton;

typedef struct {
    bool  down[VW_BTN_COUNT];
    bool  pressed[VW_BTN_COUNT];   // edge this frame
    bool  repeated[VW_BTN_COUNT];  // edge or auto-repeat tick while held
    float held_time[VW_BTN_COUNT];

    float nav_x;   // -1..1, deadzoned left stick
    float nav_y;

    bool  touch_active;
    bool  touch_pressed;
    bool  touch_released;
    float touch_x, touch_y;
    float touch_dx, touch_dy;
    float touch_start_x, touch_start_y;
} VwInput;

void input_init(void);
void input_shutdown(void);
void input_update(VwInput *in, float dt);

#endif

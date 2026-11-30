// VitaWave - design tokens. Pure black OLED background, electric blue accent.
#ifndef VW_THEME_H
#define VW_THEME_H

#include "ui/draw.h"

#define VW_SCREEN_W 960
#define VW_SCREEN_H 544

#define VW_SIDEBAR_W   92.f
#define VW_CONTENT_X   116.f
#define VW_CONTENT_W   (VW_SCREEN_W - VW_CONTENT_X - 28.f)
#define VW_CONTENT_Y   24.f
#define VW_MINI_BAR_H  70.f
#define VW_CONTENT_H   (VW_SCREEN_H - VW_CONTENT_Y - VW_MINI_BAR_H - 12.f)
#define VW_PAD         24.f
#define VW_ROW_H       58.f

#define VW_C_BG        VW_RGB(0, 0, 0)
#define VW_C_PANEL     VW_RGB(10, 12, 16)
#define VW_C_PANEL2    VW_RGB(17, 20, 27)
#define VW_C_PANEL3    VW_RGB(24, 28, 38)
#define VW_C_LINE      VW_RGB(32, 37, 50)
#define VW_C_ACCENT    VW_RGB(64, 140, 255)
#define VW_C_ACCENT_HI VW_RGB(120, 178, 255)
#define VW_C_ACCENT_LO VW_RGB(24, 84, 220)
#define VW_C_ACCENT_BG VW_RGBA(64, 140, 255, 34)
#define VW_C_TEXT      VW_RGB(255, 255, 255)
#define VW_C_TEXT_DIM  VW_RGB(168, 175, 190)
#define VW_C_TEXT_FAINT VW_RGB(118, 126, 144)
#define VW_C_DANGER    VW_RGB(255, 82, 102)
#define VW_C_SUCCESS   VW_RGB(62, 214, 150)
#define VW_C_WARN      VW_RGB(255, 190, 92)

#endif

// VitaWave - baked TTF text rendering (Roboto, packed by stb_truetype)
#ifndef VW_FONT_H
#define VW_FONT_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    VW_FONT_REGULAR = 0,
    VW_FONT_MEDIUM,
    VW_FONT_FACE_COUNT
} VwFontFace;

typedef enum {
    VW_TEXT_SMALL = 0,   // 15 px - captions, labels, timestamps
    VW_TEXT_BODY,        // 19 px - list subtitles, body copy
    VW_TEXT_MED,         // 24 px - list titles, buttons
    VW_TEXT_TITLE,       // 32 px - screen titles, hero
    VW_TEXT_STYLE_COUNT
} VwTextStyle;

bool font_init(void);
void font_shutdown(void);

int font_line_height(VwTextStyle style);
int font_ascent(VwTextStyle style);
int font_size_px(VwTextStyle style);

int text_width(VwFontFace face, VwTextStyle style, const char *text);
int text_width_n(VwFontFace face, VwTextStyle style, const char *text, int byte_len);

// y is the top of the line box; the baseline is derived from the font metrics.
void draw_text(VwFontFace face, VwTextStyle style, int x, int y, uint32_t color,
               const char *text);
void draw_text_right(VwFontFace face, VwTextStyle style, int right_x, int y, uint32_t color,
                     const char *text);
void draw_text_center(VwFontFace face, VwTextStyle style, int center_x, int y, uint32_t color,
                      const char *text);
// Clips at max_w and appends an ellipsis when the text does not fit.
void draw_text_clipped(VwFontFace face, VwTextStyle style, int x, int y, int max_w,
                       uint32_t color, const char *text);

#endif

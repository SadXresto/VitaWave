// VitaWave - the console's own text-entry dialog (SceIme).
// The app used to draw a custom on-screen keyboard; the firmware one is
// localised, handles accents and emoji input, and costs us no GPU time.
#ifndef VW_IME_H
#define VW_IME_H

#include <stdbool.h>

// Loads the IME system module. Safe to call once at startup.
void ime_init(void);

// Opens the dialog. `initial` may be NULL. Returns false if the dialog could
// not be created (module missing, already open).
bool ime_open(const char *title, const char *initial, int max_chars);
bool ime_active(void);

// Call once per frame while ime_active(). Returns 1 when the user confirmed
// (out receives UTF-8 text), -1 when cancelled, 0 while still open.
int ime_poll(char *out, int out_len);

#endif

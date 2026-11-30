// VitaWave - user settings, persisted as JSON in ux0:/data/VitaWave
#ifndef VW_SETTINGS_H
#define VW_SETTINGS_H

#include <stdbool.h>

typedef struct {
    float volume;              // 0..1
    int   repeat;              // VwRepeatMode
    bool  shuffle;
    int   last_tab;
    bool  scan_on_start;
    bool  show_track_numbers;
    int   artwork_quality;     // 0 = small (150px), 1 = large (480px) when available
    char  jamendo_client_id[64];
} VwSettings;

void settings_defaults(VwSettings *s);
bool settings_load(VwSettings *s);
bool settings_save(const VwSettings *s);

#endif

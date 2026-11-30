// VitaWave - Vita system services: networking, app paths, power, clock
#ifndef VW_PLATFORM_H
#define VW_PLATFORM_H

#include <stdbool.h>

#define VW_APP_DIR  "app0:"
#define VW_DATA_DIR "ux0:/data/VitaWave"

bool platform_init(void);
void platform_shutdown(void);

const char *platform_data_dir(void);

bool platform_network_connected(void);
void platform_network_poll(void);
const char *platform_network_state_text(void);

int  platform_battery_percent(void);
bool platform_charging(void);
// True when the system clock looks plausible for TLS certificate validation.
bool platform_clock_valid(void);
void platform_clock_string(char *out, int n);

#endif

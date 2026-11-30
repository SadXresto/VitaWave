// VitaWave - logging to ux0:/data/VitaWave/vitawave.log plus an error slot
#ifndef VW_LOG_H
#define VW_LOG_H

#include <stddef.h>

void log_init(const char *path);
void log_shutdown(void);
void log_write(const char *level, const char *fmt, ...);
void log_set_error(const char *fmt, ...);
const char *log_last_error(void);
void log_clear_error(void);

#define LOGI(...) log_write("I", __VA_ARGS__)
#define LOGW(...) log_write("W", __VA_ARGS__)
#define LOGE(...) log_write("E", __VA_ARGS__)

#endif

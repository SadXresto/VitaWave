#include "core/log.h"

#include "core/fs.h"
#include "core/util.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char            s_log_path[512];
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static int             s_line_budget = 4000;
static char            s_last_error[512];

void log_init(const char *path) {
    pthread_mutex_lock(&s_lock);
    snprintf(s_log_path, sizeof s_log_path, "%s", path ? path : "");
    pthread_mutex_unlock(&s_lock);
    if (!s_log_path[0]) return;
    int64_t sz = fs_size(s_log_path);
    if (sz > 512 * 1024) {
        char old[520];
        snprintf(old, sizeof old, "%s.old", s_log_path);
        fs_remove(old);
        fs_rename(s_log_path, old);
    }
    LOGI("---- VitaWave %s started ----", "1.0");
}

void log_shutdown(void) {
    pthread_mutex_lock(&s_lock);
    s_log_path[0] = '\0';
    pthread_mutex_unlock(&s_lock);
}

void log_write(const char *level, const char *fmt, ...) {
    if (!s_log_path[0]) return;
    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    pthread_mutex_lock(&s_lock);
    if (s_line_budget <= 0) {
        pthread_mutex_unlock(&s_lock);
        return;
    }
    s_line_budget--;
    FILE *f = fopen(s_log_path, "a");
    if (f) {
        fprintf(f, "[%8llu] %s %s\n", (unsigned long long)(util_now_ms() % 100000000ULL), level,
                msg);
        fclose(f);
    }
    if (s_line_budget == 0) {
        f = fopen(s_log_path, "a");
        if (f) {
            fprintf(f, "(log line budget reached; further lines suppressed)\n");
            fclose(f);
        }
    }
    pthread_mutex_unlock(&s_lock);
}

void log_set_error(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    pthread_mutex_lock(&s_lock);
    vsnprintf(s_last_error, sizeof s_last_error, fmt, ap);
    pthread_mutex_unlock(&s_lock);
    va_end(ap);
    LOGW("error: %s", s_last_error);
}

const char *log_last_error(void) { return s_last_error; }

void log_clear_error(void) {
    pthread_mutex_lock(&s_lock);
    s_last_error[0] = '\0';
    pthread_mutex_unlock(&s_lock);
}

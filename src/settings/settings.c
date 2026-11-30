#include "settings/settings.h"

#include "core/fs.h"
#include "core/log.h"
#include "core/str.h"
#include "core/util.h"
#include "platform/platform.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETTINGS_FILE "settings.json"

static void settings_path(char *out, size_t n) {
    fs_path_join(out, n, platform_data_dir(), SETTINGS_FILE);
}

void settings_defaults(VwSettings *s) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->volume = 0.85f;
    s->repeat = 0;
    s->shuffle = false;
    s->last_tab = 0;
    s->scan_on_start = true;
    s->show_track_numbers = true;
    s->artwork_quality = 1;
}

static int json_int(const cJSON *o, const char *key, int fallback) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? (int)v->valuedouble : fallback;
}

static bool json_bool(const cJSON *o, const char *key, bool fallback) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    if (cJSON_IsBool(v)) return cJSON_IsTrue(v);
    if (cJSON_IsNumber(v)) return v->valueint != 0;
    return fallback;
}

bool settings_load(VwSettings *s) {
    if (!s) return false;
    settings_defaults(s);
    char path[VW_PATH_MAX];
    settings_path(path, sizeof path);
    char *text = fs_read_file(path, NULL);
    if (!text) return false;

    cJSON *root = cJSON_Parse(text);
    free(text);
    if (!root) {
        LOGW("settings: %s is not valid JSON, using defaults", path);
        return false;
    }

    const cJSON *v;
    v = cJSON_GetObjectItemCaseSensitive(root, "volume");
    if (cJSON_IsNumber(v)) s->volume = util_clampf((float)v->valuedouble, 0.f, 1.f);
    s->repeat = json_int(root, "repeat", s->repeat);
    if (s->repeat < 0 || s->repeat > 2) s->repeat = 0;
    s->shuffle = json_bool(root, "shuffle", s->shuffle);
    s->last_tab = json_int(root, "last_tab", s->last_tab);
    if (s->last_tab < 0 || s->last_tab > 7) s->last_tab = 0;
    s->scan_on_start = json_bool(root, "scan_on_start", s->scan_on_start);
    s->show_track_numbers = json_bool(root, "show_track_numbers", s->show_track_numbers);
    s->artwork_quality = json_int(root, "artwork_quality", s->artwork_quality);
    if (s->artwork_quality < 0 || s->artwork_quality > 1) s->artwork_quality = 1;
    v = cJSON_GetObjectItemCaseSensitive(root, "jamendo_client_id");
    if (cJSON_IsString(v) && v->valuestring)
        util_copy(s->jamendo_client_id, sizeof s->jamendo_client_id, v->valuestring);

    cJSON_Delete(root);
    LOGI("settings loaded");
    return true;
}

bool settings_save(const VwSettings *s) {
    if (!s) return false;
    cJSON *root = cJSON_CreateObject();
    if (!root) return false;
    cJSON_AddNumberToObject(root, "volume", s->volume);
    cJSON_AddNumberToObject(root, "repeat", s->repeat);
    cJSON_AddBoolToObject(root, "shuffle", s->shuffle);
    cJSON_AddNumberToObject(root, "last_tab", s->last_tab);
    cJSON_AddBoolToObject(root, "scan_on_start", s->scan_on_start);
    cJSON_AddBoolToObject(root, "show_track_numbers", s->show_track_numbers);
    cJSON_AddNumberToObject(root, "artwork_quality", s->artwork_quality);
    if (s->jamendo_client_id[0])
        cJSON_AddStringToObject(root, "jamendo_client_id", s->jamendo_client_id);

    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!text) return false;

    char path[VW_PATH_MAX];
    settings_path(path, sizeof path);
    fs_mkdir_p(platform_data_dir());
    bool ok = fs_write_text_atomic(path, text);
    free(text);
    if (!ok) LOGE("settings: could not write %s", path);
    return ok;
}

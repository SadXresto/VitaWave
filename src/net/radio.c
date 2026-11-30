#include "net/online.h"

#include "core/log.h"
#include "core/str.h"
#include "core/util.h"
#include "net/http.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Radio Browser mirrors; a couple of hosts are tried because any single mirror
// can be down or slow at a given moment.
static const char *kMirrors[] = {
    "https://de1.api.radio-browser.info",
    "https://nl1.api.radio-browser.info",
    "https://at1.api.radio-browser.info",
};
#define MIRROR_COUNT ((int)(sizeof kMirrors / sizeof kMirrors[0]))

// Tags are sent to Radio Browser as-is; labels are what the UI shows.
static const char *kGenres[] = {"jazz", "classical", "rock", "pop", "electronic",
                                "chillout", "ambient", "hiphop", "blues", "country"};
static const char *kGenreLabels[] = {"Jazz", "Classical", "Rock", "Pop", "Electronic",
                                     "Chillout", "Ambient", "Hip-Hop", "Blues", "Country"};

int radio_genre_count(void) { return (int)(sizeof kGenres / sizeof kGenres[0]); }

const char *radio_genre_name(int index) {
    if (index < 0 || index >= radio_genre_count()) return "";
    return kGenreLabels[index];
}

static bool fetch_json(const char *path, cJSON **out, VwOnlineList *list) {
    *out = NULL;
    char err[160] = "";
    for (int i = 0; i < MIRROR_COUNT; ++i) {
        char url[640];
        snprintf(url, sizeof url, "%s%s", kMirrors[i], path);
        char *body = http_get(url, NULL, err, sizeof err);
        if (!body) continue;
        cJSON *root = cJSON_Parse(body);
        free(body);
        if (root) {
            *out = root;
            return true;
        }
        LOGW("radio: bad JSON from %s", kMirrors[i]);
    }
    online_list_fail(list, err[0] ? err : "Radio directory unreachable");
    return false;
}

static void station_from_json(const cJSON *o, VwOnlineItem *it) {
    memset(it, 0, sizeof *it);

    const cJSON *hls = cJSON_GetObjectItemCaseSensitive(o, "hls");
    if (cJSON_IsNumber(hls) && hls->valueint != 0) return;   // HLS is not playable

    const cJSON *codec = cJSON_GetObjectItemCaseSensitive(o, "codec");
    if (!cJSON_IsString(codec) || !codec->valuestring) return;
    if (!str_icontains(codec->valuestring, "mp3")) return;   // stream decoder is MP3 only

    const cJSON *url = cJSON_GetObjectItemCaseSensitive(o, "url_resolved");
    if (!cJSON_IsString(url) || !url->valuestring || !url->valuestring[0])
        url = cJSON_GetObjectItemCaseSensitive(o, "url");
    if (!cJSON_IsString(url) || !url->valuestring || !util_starts_with(url->valuestring, "http"))
        return;

    // HLS playlists are not decodable on the Vita, even when tagged MP3.
    if (strstr(url->valuestring, ".m3u8")) return;

    const cJSON *lastok = cJSON_GetObjectItemCaseSensitive(o, "lastcheckok");
    if (cJSON_IsNumber(lastok) && lastok->valueint == 0) return;   // known dead

    const cJSON *name = cJSON_GetObjectItemCaseSensitive(o, "name");
    if (cJSON_IsString(name) && name->valuestring)
        util_copy(it->title, sizeof it->title, name->valuestring);
    util_trim(it->title);
    if (!it->title[0]) return;

    const cJSON *country = cJSON_GetObjectItemCaseSensitive(o, "country");
    if (cJSON_IsString(country) && country->valuestring)
        util_copy(it->artist, sizeof it->artist, country->valuestring);

    const cJSON *tags = cJSON_GetObjectItemCaseSensitive(o, "tags");
    if (cJSON_IsString(tags) && tags->valuestring) {
        util_copy(it->subtitle, sizeof it->subtitle, tags->valuestring);
        char *comma = strchr(it->subtitle, ',');
        if (comma) *comma = '\0';
        util_trim(it->subtitle);
    }
    if (!it->subtitle[0]) util_copy(it->subtitle, sizeof it->subtitle, "Internet radio");

    const cJSON *favicon = cJSON_GetObjectItemCaseSensitive(o, "favicon");
    if (cJSON_IsString(favicon) && favicon->valuestring &&
        util_starts_with(favicon->valuestring, "http"))
        util_copy(it->art_url, sizeof it->art_url, favicon->valuestring);

    const cJSON *uuid = cJSON_GetObjectItemCaseSensitive(o, "stationuuid");
    if (cJSON_IsString(uuid) && uuid->valuestring)
        util_copy(it->id, sizeof it->id, uuid->valuestring);

    const cJSON *bitrate = cJSON_GetObjectItemCaseSensitive(o, "bitrate");
    if (cJSON_IsNumber(bitrate)) it->bitrate = (int)bitrate->valuedouble;

    util_copy(it->stream_url, sizeof it->stream_url, url->valuestring);
    it->source = VW_SRC_RADIO;
    it->duration_ms = 0;
}

static bool parse_stations(cJSON *root, VwOnlineList *out) {
    if (!cJSON_IsArray(root)) return false;
    const cJSON *o = NULL;
    cJSON_ArrayForEach(o, root) {
        VwOnlineItem it;
        station_from_json(o, &it);
        if (it.stream_url[0]) online_list_add(out, &it);
    }
    return true;
}

static bool load(const char *path, VwOnlineList *out, const char *label) {
    if (!out) return false;
    online_list_clear(out);
    cJSON *root = NULL;
    if (!fetch_json(path, &root, out)) return false;
    parse_stations(root, out);
    cJSON_Delete(root);
    out->ok = true;
    util_copy(out->title, sizeof out->title, label);
    LOGI("radio: %d stations (%s)", out->count, label);
    return true;
}

bool radio_top(VwOnlineList *out, int limit) {
    char path[256];
    if (limit <= 0) limit = 40;
    snprintf(path, sizeof path,
             "/json/stations/topclick/%d?hidebroken=true", limit);
    return load(path, out, "Popular stations");
}

bool radio_search(VwOnlineList *out, const char *query, int limit) {
    if (!query || !*query) return false;
    StrBuf enc;
    sb_init(&enc);
    str_url_encode(&enc, query);
    char path[640];
    if (limit <= 0) limit = 40;
    snprintf(path, sizeof path,
             "/json/stations/search?name=%s&limit=%d&hidebroken=true&codec=MP3"
             "&order=clickcount&reverse=true",
             sb_cstr(&enc), limit);
    bool ok = load(path, out, "Radio search");
    sb_free(&enc);
    return ok;
}

bool radio_by_tag(VwOnlineList *out, const char *tag, int limit) {
    if (!tag || !*tag) return false;
    char path[384];
    if (limit <= 0) limit = 40;
    snprintf(path, sizeof path,
             "/json/stations/bytagexact/%s?limit=%d&hidebroken=true"
             "&order=clickcount&reverse=true",
             tag, limit);
    return load(path, out, "Radio stations");
}

bool radio_by_genre(VwOnlineList *out, int genre_index, int limit) {
    if (genre_index < 0 || genre_index >= radio_genre_count()) return false;
    return radio_by_tag(out, kGenres[genre_index], limit);
}

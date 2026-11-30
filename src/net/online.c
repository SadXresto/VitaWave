#include "net/online.h"

#include "core/log.h"
#include "core/str.h"
#include "core/util.h"
#include "net/http.h"

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UA "VitaWave/1.0 (PS Vita)"

// ---------------------------------------------------------------------------
// List plumbing
// ---------------------------------------------------------------------------
VwOnlineList *online_list_create(void) {
    return (VwOnlineList *)calloc(1, sizeof(VwOnlineList));
}

void online_list_free(VwOnlineList *list) {
    if (!list) return;
    free(list->items);
    free(list);
}

void online_list_clear(VwOnlineList *list) {
    if (!list) return;
    list->count = 0;
    list->ok = false;
    list->error[0] = '\0';
    list->title[0] = '\0';
}

bool online_list_add(VwOnlineList *list, const VwOnlineItem *item) {
    if (!list || !item) return false;
    if (list->count >= list->cap) {
        int cap = list->cap ? list->cap * 2 : 16;
        VwOnlineItem *grown = (VwOnlineItem *)realloc(list->items, sizeof(VwOnlineItem) * (size_t)cap);
        if (!grown) return false;
        list->items = grown;
        list->cap = cap;
    }
    // Every list entry comes from a remote catalogue, so its text can contain
    // latin-1 or stray control bytes. Normalise once, here, instead of trusting
    // it to the renderer.
    VwOnlineItem *dst = &list->items[list->count++];
    *dst = *item;
    char clean[320];
    util_safe_utf8(clean, sizeof clean, dst->title);
    util_copy(dst->title, sizeof dst->title, clean);
    util_safe_utf8(clean, sizeof clean, dst->artist);
    util_copy(dst->artist, sizeof dst->artist, clean);
    util_safe_utf8(clean, sizeof clean, dst->subtitle);
    util_copy(dst->subtitle, sizeof dst->subtitle, clean);
    return true;
}

void online_list_fail(VwOnlineList *list, const char *message) {
    if (!list) return;
    list->ok = false;
    util_copy(list->error, sizeof list->error, message ? message : "Request failed");
    LOGW("online: %s", list->error);
}

static cJSON *get_json(const char *url, VwOnlineList *list) {
    char err[160] = "";
    char *body = http_get(url, NULL, err, sizeof err);
    if (!body) {
        online_list_fail(list, err[0] ? err : "Network request failed");
        return NULL;
    }
    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) {
        online_list_fail(list, "The service returned an unexpected response");
        return NULL;
    }
    return root;
}

static const char *json_str(const cJSON *o, const char *key) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return (cJSON_IsString(v) && v->valuestring) ? v->valuestring : NULL;
}

static int json_int(const cJSON *o, const char *key, int fallback) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? (int)v->valuedouble : fallback;
}

// ---------------------------------------------------------------------------
// Audius
// ---------------------------------------------------------------------------
static void audius_from_json(const cJSON *o, VwOnlineItem *it) {
    memset(it, 0, sizeof *it);
    const char *id = json_str(o, "id");
    const char *title = json_str(o, "title");
    if (!id || !title) return;
    util_copy(it->id, sizeof it->id, id);
    util_copy(it->title, sizeof it->title, title);

    const cJSON *user = cJSON_GetObjectItemCaseSensitive(o, "user");
    const char *artist = user ? json_str(user, "name") : NULL;
    util_copy(it->artist, sizeof it->artist, artist ? artist : "Audius");

    const cJSON *art = cJSON_GetObjectItemCaseSensitive(o, "artwork");
    if (art) {
        const char *url = json_str(art, "480x480");
        if (!url) url = json_str(art, "150x150");
        if (url) util_copy(it->art_url, sizeof it->art_url, url);
    }
    it->duration_ms = json_int(o, "duration", 0) * 1000;
    util_copy(it->subtitle, sizeof it->subtitle, "Audius");
    snprintf(it->stream_url, sizeof it->stream_url,
             "https://api.audius.co/v1/tracks/%s/stream?app_name=VitaWave", id);
    it->source = VW_SRC_AUDIUS;
}

static bool audius_load(const char *path, VwOnlineList *out, const char *label) {
    online_list_clear(out);
    char url[768];
    snprintf(url, sizeof url, "https://api.audius.co%s", path);
    cJSON *root = get_json(url, out);
    if (!root) return false;
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    if (cJSON_IsArray(data)) {
        const cJSON *o = NULL;
        cJSON_ArrayForEach(o, data) {
            VwOnlineItem it;
            audius_from_json(o, &it);
            if (it.stream_url[0]) online_list_add(out, &it);
        }
    }
    cJSON_Delete(root);
    if (out->count == 0) {
        online_list_fail(out, "No tracks were returned");
        return false;
    }
    out->ok = true;
    util_copy(out->title, sizeof out->title, label);
    return true;
}

bool audius_trending(VwOnlineList *out, int limit) {
    if (!out) return false;
    char path[192];
    if (limit <= 0) limit = 30;
    snprintf(path, sizeof path, "/v1/tracks/trending?app_name=VitaWave&limit=%d", limit);
    return audius_load(path, out, "Trending on Audius");
}

bool audius_search(VwOnlineList *out, const char *query, int limit) {
    if (!out || !query || !*query) return false;
    StrBuf enc;
    sb_init(&enc);
    str_url_encode(&enc, query);
    char path[640];
    if (limit <= 0) limit = 30;
    snprintf(path, sizeof path, "/v1/tracks/search?query=%s&app_name=VitaWave&limit=%d",
             sb_cstr(&enc), limit);
    bool ok = audius_load(path, out, "Audius search");
    sb_free(&enc);
    return ok;
}

// ---------------------------------------------------------------------------
// Archive.org
// ---------------------------------------------------------------------------
bool archive_search(VwOnlineList *out, const char *query, int limit) {
    if (!out || !query || !*query) return false;
    online_list_clear(out);
    StrBuf q;
    sb_init(&q);
    str_url_encode(&q, query);
    char url[900];
    if (limit <= 0) limit = 30;
    snprintf(url, sizeof url,
             "https://archive.org/advancedsearch.php?q=%s+AND+mediatype%%3Aaudio+AND+format%%3AMP3"
             "&fl%%5B%%5D=identifier&fl%%5B%%5D=title&fl%%5B%%5D=creator&fl%%5B%%5D=year"
             "&rows=%d&page=1&output=json",
             sb_cstr(&q), limit);
    sb_free(&q);

    cJSON *root = get_json(url, out);
    if (!root) return false;
    const cJSON *resp = cJSON_GetObjectItemCaseSensitive(root, "response");
    const cJSON *docs = resp ? cJSON_GetObjectItemCaseSensitive(resp, "docs") : NULL;
    if (cJSON_IsArray(docs)) {
        const cJSON *o = NULL;
        cJSON_ArrayForEach(o, docs) {
            const char *id = json_str(o, "identifier");
            const char *title = json_str(o, "title");
            if (!id || !title) continue;
            VwOnlineItem it;
            memset(&it, 0, sizeof it);
            util_copy(it.id, sizeof it.id, id);
            util_copy(it.title, sizeof it.title, title);
            const char *creator = json_str(o, "creator");
            util_copy(it.artist, sizeof it.artist, creator ? creator : "Archive.org");
            const cJSON *year = cJSON_GetObjectItemCaseSensitive(o, "year");
            if (cJSON_IsString(year) && year->valuestring)
                util_copy(it.subtitle, sizeof it.subtitle, year->valuestring);
            if (!it.subtitle[0]) util_copy(it.subtitle, sizeof it.subtitle, "Archive.org album");
            // Placeholder URL: selecting the entry expands the album's tracks.
            snprintf(it.stream_url, sizeof it.stream_url, "archive:%s", id);
            it.source = VW_SRC_ARCHIVE;
            online_list_add(out, &it);
        }
    }
    cJSON_Delete(root);
    if (out->count == 0) {
        online_list_fail(out, "No Archive.org albums matched");
        return false;
    }
    out->ok = true;
    util_copy(out->title, sizeof out->title, "Archive.org");
    return true;
}

bool archive_tracks(VwOnlineList *out, const char *identifier) {
    if (!out || !identifier || !*identifier) return false;
    online_list_clear(out);
    StrBuf enc;
    sb_init(&enc);
    str_url_encode(&enc, identifier);
    char url[640];
    snprintf(url, sizeof url, "https://archive.org/metadata/%s", sb_cstr(&enc));
    sb_free(&enc);

    cJSON *root = get_json(url, out);
    if (!root) return false;
    const cJSON *files = cJSON_GetObjectItemCaseSensitive(root, "files");
    const cJSON *meta = cJSON_GetObjectItemCaseSensitive(root, "metadata");
    const char *album = meta ? json_str(meta, "title") : NULL;
    const char *creator = meta ? json_str(meta, "creator") : NULL;

    if (cJSON_IsArray(files)) {
        const cJSON *o = NULL;
        cJSON_ArrayForEach(o, files) {
            const char *format = json_str(o, "format");
            const char *name = json_str(o, "name");
            if (!name || !format) continue;
            if (!str_icontains(format, "mp3")) continue;   // keep to what we can decode
            VwOnlineItem it;
            memset(&it, 0, sizeof it);
            util_copy(it.title, sizeof it.title,
                      json_str(o, "title") ? json_str(o, "title") : name);
            util_copy(it.artist, sizeof it.artist, creator ? creator : "Archive.org");
            util_copy(it.subtitle, sizeof it.subtitle, album ? album : "Archive.org");
            it.duration_ms = (int)(atof(json_str(o, "length") ? json_str(o, "length") : "0") * 1000);

            // The file name is a path component that needs percent encoding but
            // keeps its slashes.
            StrBuf path;
            sb_init(&path);
            const char *p = name;
            while (*p) {
                if (*p == '/') {
                    sb_appendc(&path, '/');
                    ++p;
                } else {
                    char seg[2] = {*p, 0};
                    str_url_encode(&path, seg);
                    ++p;
                }
            }
            StrBuf idenc;
            sb_init(&idenc);
            str_url_encode(&idenc, identifier);
            snprintf(it.stream_url, sizeof it.stream_url, "https://archive.org/download/%s/%s",
                     sb_cstr(&idenc), sb_cstr(&path));
            sb_free(&idenc);
            sb_free(&path);

            it.source = VW_SRC_ARCHIVE;
            online_list_add(out, &it);
        }
    }
    cJSON_Delete(root);
    if (out->count == 0) {
        online_list_fail(out, "This album has no MP3 files");
        return false;
    }
    out->ok = true;
    util_copy(out->title, sizeof out->title, album ? album : "Archive.org album");
    return true;
}

// ---------------------------------------------------------------------------
// Jamendo (optional, needs the user's own client id)
// ---------------------------------------------------------------------------
bool jamendo_search(VwOnlineList *out, const char *query, int limit, const char *client_id) {
    if (!out) return false;
    online_list_clear(out);
    if (!client_id || !*client_id) {
        online_list_fail(out, "Add your Jamendo client ID in Settings to use Jamendo");
        return false;
    }
    if (limit <= 0) limit = 30;
    StrBuf enc;
    sb_init(&enc);
    str_url_encode(&enc, query ? query : "");

    char url[1024];
    snprintf(url, sizeof url,
             "https://api.jamendo.com/v3.0/tracks/?client_id=%s&format=json&limit=%d"
             "&audioformat=mp32&include=musicinfo&search=%s",
             client_id, limit, sb_cstr(&enc));
    sb_free(&enc);

    cJSON *root = get_json(url, out);
    if (!root) return false;
    const cJSON *results = cJSON_GetObjectItemCaseSensitive(root, "results");
    if (cJSON_IsArray(results)) {
        const cJSON *o = NULL;
        cJSON_ArrayForEach(o, results) {
            const char *audio = json_str(o, "audio");
            if (!audio) continue;
            VwOnlineItem it;
            memset(&it, 0, sizeof it);
            util_copy(it.title, sizeof it.title,
                      json_str(o, "name") ? json_str(o, "name") : "Jamendo track");
            util_copy(it.artist, sizeof it.artist,
                      json_str(o, "artist_name") ? json_str(o, "artist_name") : "Jamendo");
            util_copy(it.subtitle, sizeof it.subtitle,
                      json_str(o, "album_name") ? json_str(o, "album_name") : "Jamendo");
            util_copy(it.art_url, sizeof it.art_url,
                      json_str(o, "image") ? json_str(o, "image") : "");
            it.duration_ms = json_int(o, "duration", 0) * 1000;
            util_copy(it.stream_url, sizeof it.stream_url, audio);
            it.source = VW_SRC_JAMENDO;
            online_list_add(out, &it);
        }
    }
    cJSON_Delete(root);
    if (out->count == 0) {
        online_list_fail(out, "Jamendo returned no tracks");
        return false;
    }
    out->ok = true;
    util_copy(out->title, sizeof out->title, "Jamendo");
    return true;
}

// ---------------------------------------------------------------------------
// Direct stream URL
// ---------------------------------------------------------------------------
bool online_direct_stream(VwOnlineList *out, const char *url, const char *label) {
    if (!out) return false;
    online_list_clear(out);
    if (!url || (!util_starts_with(url, "http://") && !util_starts_with(url, "https://"))) {
        online_list_fail(out, "Enter a stream URL starting with http:// or https://");
        return false;
    }
    VwOnlineItem it;
    memset(&it, 0, sizeof it);
    util_copy(it.title, sizeof it.title, (label && *label) ? label : "Custom stream");
    util_copy(it.artist, sizeof it.artist, "Added by you");
    util_copy(it.subtitle, sizeof it.subtitle, "Custom stream");
    util_copy(it.stream_url, sizeof it.stream_url, url);
    it.source = VW_SRC_RADIO;
    online_list_add(out, &it);
    out->ok = true;
    util_copy(out->title, sizeof out->title, "Custom stream");
    return true;
}

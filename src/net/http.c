#include "net/http.h"

#include "core/fs.h"
#include "core/log.h"
#include "core/ringbuf.h"
#include "core/str.h"
#include "core/thread.h"
#include "core/util.h"
#include "platform/platform.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>

#define CA_PATH "app0:/assets/ca/cacert.pem"
#define STREAM_RING_BYTES (512u * 1024u)
#define SNIFF_BYTES 512
#define MAX_META 4080

static bool s_curl_ready = false;
static bool s_insecure = false;
static char s_note[160];
static pthread_once_t s_once = PTHREAD_ONCE_INIT;

static void http_init_once(void) {
    CURLcode rc = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (rc != CURLE_OK) {
        LOGE("curl_global_init failed: %d", (int)rc);
        return;
    }
    s_curl_ready = true;
    if (!platform_clock_valid()) {
        s_insecure = true;
        util_copy(s_note, sizeof s_note,
                  "Console clock is not set: TLS certificates cannot be verified.");
        LOGW("http: %s", s_note);
    } else if (!fs_exists(CA_PATH)) {
        s_insecure = true;
        util_copy(s_note, sizeof s_note, "CA bundle missing from the application package.");
        LOGW("http: %s", s_note);
    }
    LOGI("http: ready (%s)", s_insecure ? "verification disabled" : "verifying certificates");
}

void http_init(void) { pthread_once(&s_once, http_init_once); }

void http_shutdown(void) {
    if (s_curl_ready) {
        curl_global_cleanup();
        s_curl_ready = false;
    }
}

bool http_insecure_mode(void) { return s_insecure; }
const char *http_last_transport_note(void) { return s_note; }

static void apply_common(CURL *h, const char *ua, bool verify) {
    curl_easy_setopt(h, CURLOPT_USERAGENT, ua ? ua : "VitaWave/1.0 (PS Vita)");
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_MAXREDIRS, 6L);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(h, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, verify ? 1L : 0L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, verify ? 2L : 0L);
    if (verify) curl_easy_setopt(h, CURLOPT_CAINFO, CA_PATH);
    // Some CDNs only speak TLS 1.2+; mbedTLS negotiates that by default.
}

// ---------------------------------------------------------------------------
// Simple GET
// ---------------------------------------------------------------------------
typedef struct {
    char  *data;
    size_t len;
    size_t cap;
    bool   oom;
} MemBuf;

static size_t get_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    MemBuf *m = (MemBuf *)userdata;
    size_t n = size * nmemb;
    if (m->len + n > 8u * 1024u * 1024u) {   // never buffer an unbounded response
        m->oom = true;
        return 0;
    }
    if (m->len + n + 1 > m->cap) {
        size_t cap = m->cap ? m->cap : 4096;
        while (cap < m->len + n + 1) cap *= 2;
        char *p = (char *)realloc(m->data, cap);
        if (!p) {
            m->oom = true;
            return 0;
        }
        m->data = p;
        m->cap = cap;
    }
    memcpy(m->data + m->len, ptr, n);
    m->len += n;
    m->data[m->len] = '\0';
    return n;
}

static char *get_once(const char *url, bool verify, long timeout_s, size_t *out_len, char *err,
                      size_t err_len) {
    CURL *h = curl_easy_init();
    if (!h) {
        snprintf(err, err_len, "Out of memory");
        return NULL;
    }
    MemBuf m;
    memset(&m, 0, sizeof m);
    char curlerr[CURL_ERROR_SIZE];
    curlerr[0] = '\0';

    apply_common(h, "VitaWave/1.0 (PS Vita)", verify);
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, get_write_cb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &m);
    curl_easy_setopt(h, CURLOPT_TIMEOUT, timeout_s > 0 ? timeout_s : 20L);
    curl_easy_setopt(h, CURLOPT_ERRORBUFFER, curlerr);

    CURLcode rc = curl_easy_perform(h);
    long status = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(h);

    if (rc != CURLE_OK || m.oom) {
        if (err && err_len) {
            if (curlerr[0])
                snprintf(err, err_len, "%s", curlerr);
            else
                snprintf(err, err_len, "%s", curl_easy_strerror(rc));
        }
        free(m.data);
        return NULL;
    }
    if (status >= 400) {
        if (err && err_len) snprintf(err, err_len, "Server returned HTTP %ld", status);
        free(m.data);
        return NULL;
    }
    if (out_len) *out_len = m.len;
    if (!m.data) m.data = str_dup("");
    return m.data;
}

char *http_get(const char *url, size_t *out_len, char *err, size_t err_len) {
    http_init();
    if (!s_curl_ready) {
        if (err && err_len) snprintf(err, err_len, "Network stack not available");
        return NULL;
    }
    if (!url || !*url) {
        if (err && err_len) snprintf(err, err_len, "Empty URL");
        return NULL;
    }
    char local_err[256];
    local_err[0] = '\0';
    char *body = get_once(url, !s_insecure, 20L, out_len, local_err, sizeof local_err);
    if (body) return body;

    // One retry without verification when a valid clock still fails, which is
    // what a stale CA bundle or an unusual console time zone looks like.
    if (!s_insecure && strstr(local_err, "certificate") != NULL) {
        LOGW("http: verification failed for %s, retrying without verification", url);
        s_insecure = true;
        util_copy(s_note, sizeof s_note,
                  "TLS verification failed; requests are running unverified.");
        body = get_once(url, false, 20L, out_len, local_err, sizeof local_err);
        if (body) return body;
    }
    if (err && err_len) snprintf(err, err_len, "%s", local_err[0] ? local_err : "Network error");
    return NULL;
}

// ---------------------------------------------------------------------------
// Live stream
// ---------------------------------------------------------------------------
struct HttpStream {
    Thread          thread;
    volatile bool   running;
    volatile bool   cancel;
    volatile bool   failed;
    volatile bool   ended;

    RingBuf         ring;
    pthread_mutex_t lock;
    pthread_cond_t  cv;
    pthread_mutex_t join_lock;

    char            url[768];
    char            user_agent[64];
    bool            icy;

    char            title[192];
    char            station[128];
    char            error[192];
    long            status;

    // ICY state (curl thread only)
    int             metaint;
    int             audio_left;
    int             meta_left;
    unsigned char   meta[MAX_META];
    int             meta_used;
    bool            expect_meta_len;

    // Sniffing for .m3u/.pls playlists
    unsigned char   sniff[SNIFF_BYTES];
    int             sniff_used;
    bool            sniff_done;
    bool            framing_started;
    bool            playlist_detected;
    char            resolved[768];
};

static void notify(HttpStream *s) {
    pthread_mutex_lock(&s->lock);
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
}

static void set_error(HttpStream *s, const char *msg) {
    pthread_mutex_lock(&s->lock);
    util_copy(s->error, sizeof s->error, msg ? msg : "Stream error");
    s->failed = true;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
    LOGW("stream: %s (%s)", s->error, s->url);
}

static void parse_icy_metadata(HttpStream *s) {
    char text[MAX_META + 1];
    int n = s->meta_used < MAX_META ? s->meta_used : MAX_META;
    memcpy(text, s->meta, (size_t)n);
    text[n] = '\0';
    const char *key = "StreamTitle='";
    const char *p = strstr(text, key);
    if (!p) return;
    p += strlen(key);
    const char *end = strstr(p, "';");
    if (!end) end = strchr(p, '\'');
    if (!end) return;
    size_t len = (size_t)(end - p);
    if (len >= sizeof s->title) len = sizeof s->title - 1;
    // Station metadata is whatever bytes the server felt like sending, usually
    // latin-1. The text renderer assumes UTF-8, so normalise before storing.
    char clean[sizeof s->title];
    memcpy(clean, p, len);
    clean[len] = '\0';
    char utf8[sizeof s->title];
    util_safe_utf8(utf8, sizeof utf8, clean);
    pthread_mutex_lock(&s->lock);
    util_copy(s->title, sizeof s->title, utf8);
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
}

static void stream_append(HttpStream *s, const unsigned char *data, int len) {
    int written = 0;
    int guard = 0;
    while (written < len && !s->cancel && guard++ < 400) {
        uint32_t w = rb_write(&s->ring, data + written, (uint32_t)(len - written));
        written += (int)w;
        if (w > 0) notify(s);
        if (w == 0) thread_sleep_ms(10);
    }
}

static void icy_process(HttpStream *s, const unsigned char *data, int len) {
    if (!s->framing_started) {
        s->framing_started = true;
        if (s->metaint > 0) s->audio_left = s->metaint;
    }
    int i = 0;
    while (i < len) {
        if (s->expect_meta_len) {
            int blocks = data[i++];
            s->meta_left = blocks * 16;
            s->meta_used = 0;
            s->expect_meta_len = false;
            if (s->meta_left == 0) {
                s->audio_left = s->metaint;
            }
            continue;
        }
        if (s->audio_left > 0) {
            int take = len - i;
            if (take > s->audio_left) take = s->audio_left;
            stream_append(s, data + i, take);
            i += take;
            s->audio_left -= take;
            if (s->audio_left == 0) s->expect_meta_len = true;
            continue;
        }
        if (s->meta_left > 0) {
            int take = len - i;
            if (take > s->meta_left) take = s->meta_left;
            int room = MAX_META - s->meta_used;
            if (take > room) take = room;
            memcpy(s->meta + s->meta_used, data + i, (size_t)take);
            s->meta_used += take;
            s->meta_left -= take;
            i += take;
            if (s->meta_left == 0) {
                parse_icy_metadata(s);
                s->audio_left = s->metaint;
            }
            continue;
        }
        // No metadata framing: plain audio.
        stream_append(s, data + i, len - i);
        i = len;
    }
}

static bool looks_like_playlist(const unsigned char *buf, int len) {
    if (len < 7) return false;
    if (memcmp(buf, "#EXTM3U", 7) == 0) return true;
    if (len >= 10 && memcmp(buf, "[playlist]", 10) == 0) return true;
    if (len >= 10 && memcmp(buf, "[Internet", 9) == 0) return true;
    if (buf[0] == '<' && len > 20) {
        // Some servers return an HTML error page instead of audio.
        char tmp[24];
        int n = len < 23 ? len : 23;
        memcpy(tmp, buf, (size_t)n);
        tmp[n] = '\0';
        for (int i = 0; i < n; ++i) tmp[i] = (char)tolower((unsigned char)tmp[i]);
        if (strstr(tmp, "<html") || strstr(tmp, "<?xml")) return true;
    }
    return false;
}

static void extract_stream_url(HttpStream *s, const char *body, size_t len) {
    // M3U: first non comment line. PLS: File1=...
    const char *p = body;
    const char *end = body + len;
    const char *best = NULL;
    size_t best_len = 0;
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        if (!eol) eol = end;
        size_t l = (size_t)(eol - p);
        while (l && (p[l - 1] == '\r' || p[l - 1] == ' ')) l--;
        while (l && (*p == ' ' || *p == '\t')) {
            p++;
            l--;
        }
        if (l > 8 && (strncmp(p, "http://", 7) == 0 || strncmp(p, "https://", 8) == 0)) {
            best = p;
            best_len = l;
            break;
        }
        if (l > 6 && (strncmp(p, "File1=", 6) == 0)) {
            best = p + 6;
            best_len = l - 6;
            break;
        }
        p = eol + 1;
    }
    if (best && best_len < sizeof s->resolved) {
        memcpy(s->resolved, best, best_len);
        s->resolved[best_len] = '\0';
        util_trim(s->resolved);
        s->playlist_detected = true;
    }
}

static size_t stream_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
    HttpStream *s = (HttpStream *)userdata;
    size_t n = size * nmemb;
    if (s->cancel) return 0;

    if (!s->sniff_done) {
        int room = SNIFF_BYTES - s->sniff_used;
        size_t take = n < (size_t)room ? n : (size_t)room;
        memcpy(s->sniff + s->sniff_used, ptr, take);
        s->sniff_used += (int)take;
        if (s->sniff_used < SNIFF_BYTES) return n;

        s->sniff_done = true;
        if (looks_like_playlist(s->sniff, s->sniff_used)) {
            // An HLS manifest lists segments, not audio: handing it to the
            // MP3 decoder yields garbage. Fail with something readable.
            if (memcmp(s->sniff, "#EXT-X", 6) == 0) {
                set_error(s, "HLS (m3u8) station - pick an MP3 station instead");
                return 0;
            }
            extract_stream_url(s, (const char *)s->sniff, (size_t)s->sniff_used);
            if (!s->playlist_detected) {
                set_error(s, "Server sent a web page, not an audio stream");
                return 0;
            }
            return 0;  // abort; the thread retries with the resolved URL
        }

        int used = s->sniff_used;
        s->sniff_used = 0;
        if (s->metaint > 0)
            icy_process(s, s->sniff, used);
        else
            stream_append(s, s->sniff, used);

        // Everything past the probe buffer is audio too. Dropping it used to
        // cut the stream mid-frame at the start of every station.
        int rest = (int)(n - take);
        if (rest > 0) {
            const unsigned char *p = (const unsigned char *)ptr + take;
            if (s->metaint > 0)
                icy_process(s, p, rest);
            else
                stream_append(s, p, rest);
        }
        return n;
    }

    if (s->metaint > 0)
        icy_process(s, (const unsigned char *)ptr, (int)n);
    else
        stream_append(s, (const unsigned char *)ptr, (int)n);
    return n;
}

static size_t stream_header_cb(char *buffer, size_t size, size_t nitems, void *userdata) {
    HttpStream *s = (HttpStream *)userdata;
    size_t n = size * nitems;
    char line[256];
    size_t take = n < sizeof line - 1 ? n : sizeof line - 1;
    memcpy(line, buffer, take);
    line[take] = '\0';
    char *colon = strchr(line, ':');
    if (colon) {
        *colon = '\0';
        char *value = colon + 1;
        while (*value == ' ') value++;
        char *eol = value + strlen(value);
        while (eol > value && (eol[-1] == '\r' || eol[-1] == '\n')) *--eol = '\0';
        if (str_iequals(line, "icy-metaint")) {
            int v = atoi(value);
            if (v > 0 && v < 65536) s->metaint = v;
        } else if (str_iequals(line, "icy-name")) {
            char utf8[sizeof s->station];
            util_safe_utf8(utf8, sizeof utf8, value);
            pthread_mutex_lock(&s->lock);
            util_copy(s->station, sizeof s->station, utf8);
            pthread_mutex_unlock(&s->lock);
        }
    }
    return n;
}

static int stream_progress_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
                              curl_off_t ultotal, curl_off_t ulnow) {
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    HttpStream *s = (HttpStream *)clientp;
    return (s->cancel || !s->running) ? 1 : 0;
}

static CURLcode perform_stream(HttpStream *s, const char *url) {
    CURL *h = curl_easy_init();
    if (!h) return CURLE_OUT_OF_MEMORY;
    char curlerr[CURL_ERROR_SIZE];
    curlerr[0] = '\0';

    s->metaint = 0;
    s->audio_left = 0;
    s->meta_left = 0;
    s->meta_used = 0;
    s->expect_meta_len = false;
    s->sniff_used = 0;
    s->sniff_done = false;
    s->framing_started = false;
    s->playlist_detected = false;

    apply_common(h, s->user_agent, !s_insecure);
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, stream_write_cb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, s);
    curl_easy_setopt(h, CURLOPT_HEADERFUNCTION, stream_header_cb);
    curl_easy_setopt(h, CURLOPT_HEADERDATA, s);
    curl_easy_setopt(h, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(h, CURLOPT_XFERINFOFUNCTION, stream_progress_cb);
    curl_easy_setopt(h, CURLOPT_XFERINFODATA, s);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(h, CURLOPT_ERRORBUFFER, curlerr);
    // Ask for ICY metadata so the current song can be shown for radio.
    struct curl_slist *headers = NULL;
    if (s->icy) headers = curl_slist_append(headers, "Icy-MetaData: 1");
    if (headers) curl_easy_setopt(h, CURLOPT_HTTPHEADER, headers);

    CURLcode rc = curl_easy_perform(h);
    long status = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
    s->status = status;
    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(h);

    if (rc != CURLE_OK && curlerr[0] && !s->cancel && !s->playlist_detected) {
        char msg[192];
        snprintf(msg, sizeof msg, "%s", curlerr);
        if (rc == CURLE_PEER_FAILED_VERIFICATION || strstr(msg, "certificate")) {
            if (!s_insecure) {
                s_insecure = true;
                util_copy(s_note, sizeof s_note,
                          "TLS verification failed; requests are running unverified.");
            }
        }
        pthread_mutex_lock(&s->lock);
        util_copy(s->error, sizeof s->error, msg);
        s->failed = true;
        pthread_cond_broadcast(&s->cv);
        pthread_mutex_unlock(&s->lock);
    }
    if (status >= 400 && !s->playlist_detected) {
        char msg[96];
        snprintf(msg, sizeof msg, "Stream server returned HTTP %ld", status);
        set_error(s, msg);
    }
    return rc;
}

static void *stream_thread(void *arg) {
    HttpStream *s = (HttpStream *)arg;
    char url[sizeof s->url];
    util_copy(url, sizeof url, s->url);

    for (int attempt = 0; attempt < 3 && !s->cancel; ++attempt) {
        perform_stream(s, url);
        if (s->playlist_detected && s->resolved[0]) {
            util_copy(url, sizeof url, s->resolved);
            s->resolved[0] = '\0';
            s->playlist_detected = false;
            s->failed = false;
            s->error[0] = '\0';
            LOGI("stream: following playlist to %s", url);
            continue;
        }
        break;
    }

    pthread_mutex_lock(&s->lock);
    if (!s->failed && !s->cancel) s->ended = true;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
    return NULL;
}

HttpStream *http_stream_start(const char *url, const char *user_agent, bool icy_metadata) {
    http_init();
    if (!s_curl_ready || !url || !*url) return NULL;
    HttpStream *s = (HttpStream *)calloc(1, sizeof(HttpStream));
    if (!s) return NULL;
    if (!rb_init(&s->ring, STREAM_RING_BYTES)) {
        free(s);
        return NULL;
    }
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->cv, NULL);
    pthread_mutex_init(&s->join_lock, NULL);
    util_copy(s->url, sizeof s->url, url);
    util_copy(s->user_agent, sizeof s->user_agent,
              user_agent ? user_agent : "VitaWave/1.0 (PS Vita)");
    s->icy = icy_metadata;
    s->running = true;
    if (!thread_start(&s->thread, stream_thread, s, "vw-stream")) {
        rb_free(&s->ring);
        pthread_mutex_destroy(&s->lock);
        pthread_cond_destroy(&s->cv);
        pthread_mutex_destroy(&s->join_lock);
        free(s);
        return NULL;
    }
    return s;
}

int http_stream_read(HttpStream *s, void *buf, int len) {
    if (!s || len <= 0) return -1;
    pthread_mutex_lock(&s->lock);
    while (!s->cancel && !s->failed && !s->ended && rb_available(&s->ring) == 0) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 150000000L;
        if (ts.tv_nsec >= 1000000000L) {
            ts.tv_sec++;
            ts.tv_nsec -= 1000000000L;
        }
        pthread_cond_timedwait(&s->cv, &s->lock, &ts);
    }
    bool failed = s->failed;
    bool ended = s->ended;
    bool cancel = s->cancel;
    pthread_mutex_unlock(&s->lock);

    if (cancel) return -1;
    uint32_t got = rb_read(&s->ring, buf, (uint32_t)len);
    if (got > 0) return (int)got;
    if (failed) return -1;
    if (ended) return 0;
    return -2;  // timed out waiting; caller retries
}

const char *http_stream_title(HttpStream *s) { return s ? s->title : ""; }

void http_stream_copy_title(HttpStream *s, char *out, int out_len) {
    if (!out || out_len <= 0) return;
    out[0] = '\0';
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    util_copy(out, (size_t)out_len, s->title);
    pthread_mutex_unlock(&s->lock);
}

void http_stream_copy_error(HttpStream *s, char *out, int out_len) {
    if (!out || out_len <= 0) return;
    out[0] = '\0';
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    util_copy(out, (size_t)out_len, s->error);
    pthread_mutex_unlock(&s->lock);
}
const char *http_stream_station(HttpStream *s) { return s ? s->station : ""; }
const char *http_stream_error(HttpStream *s) { return s ? s->error : ""; }
bool http_stream_failed(HttpStream *s) { return s ? s->failed : false; }
bool http_stream_ended(HttpStream *s) { return s ? s->ended : false; }

void http_stream_stop(HttpStream *s) {
    if (!s) return;
    s->cancel = true;
    s->running = false;
    pthread_mutex_lock(&s->lock);
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->lock);
    // Two threads may stop the same stream (player teardown + decode worker).
    // The join mutex makes the pthread_join happen exactly once.
    pthread_mutex_lock(&s->join_lock);
    if (s->thread.running) thread_join(&s->thread);
    pthread_mutex_unlock(&s->join_lock);
}

void http_stream_destroy(HttpStream *s) {
    if (!s) return;
    http_stream_stop(s);
    rb_free(&s->ring);
    pthread_mutex_destroy(&s->lock);
    pthread_cond_destroy(&s->cv);
    pthread_mutex_destroy(&s->join_lock);
    free(s);
}

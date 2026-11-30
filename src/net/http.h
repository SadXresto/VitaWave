// VitaWave - libcurl wrapper: JSON GETs and live audio streams over TLS.
#ifndef VW_HTTP_H
#define VW_HTTP_H

#include <stdbool.h>
#include <stddef.h>

typedef struct HttpStream HttpStream;

void http_init(void);
void http_shutdown(void);

// True when certificate verification had to be disabled (wrong console clock
// or missing CA bundle). The UI surfaces this in Settings.
bool http_insecure_mode(void);
const char *http_last_transport_note(void);

// Blocking GET for API calls. Call from a worker thread only.
// Returns a malloc'ed NUL terminated body (caller frees) or NULL on failure.
char *http_get(const char *url, size_t *out_len, char *err, size_t err_len);

// Live stream with ICY metadata. http_stream_read blocks briefly while waiting
// for data and returns 0 at end of stream, -1 on error/cancel.
HttpStream *http_stream_start(const char *url, const char *user_agent, bool icy_metadata);
int         http_stream_read(HttpStream *s, void *buf, int len);
const char *http_stream_title(HttpStream *s);
// Copies under the stream lock: the pointers above may be rewritten by the
// network thread while the UI is reading them.
void http_stream_copy_title(HttpStream *s, char *out, int out_len);
void http_stream_copy_error(HttpStream *s, char *out, int out_len);
const char *http_stream_station(HttpStream *s);
const char *http_stream_error(HttpStream *s);
bool        http_stream_failed(HttpStream *s);
bool        http_stream_ended(HttpStream *s);
void        http_stream_stop(HttpStream *s);
void        http_stream_destroy(HttpStream *s);

#endif

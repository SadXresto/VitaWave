// VitaWave - album artwork cache. Requests are served asynchronously: the UI
// asks for a key every frame and draws the texture once it is ready.
#ifndef VW_ARTWORK_H
#define VW_ARTWORK_H

#include <stdbool.h>

#include <vita2d.h>

typedef struct VwArt VwArt;

void   artwork_init(void);
void   artwork_shutdown(void);
void   artwork_tick(void);          // UI thread, once per frame (uploads + evicts)
int    artwork_pending(void);

// `source` is an http(s) URL or a local file path with embedded artwork.
// Returns NULL while the image is still loading or when nothing is available.
VwArt *artwork_request(const char *key, const char *source);
bool   artwork_ready(const VwArt *art);
// Draws centre-cropped into the box.
void   artwork_draw(VwArt *art, float x, float y, float w, float h);
// Draws with a dim/tint overlay, for backgrounds.
void   artwork_draw_dim(VwArt *art, float x, float y, float w, float h, float dim);
// Starts a cheap background load without drawing (used for now playing).
void   artwork_prefetch(const char *key, const char *source);

#endif

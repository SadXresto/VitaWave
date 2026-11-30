// VitaWave - audio metadata extraction (ID3v2/v1, FLAC, Ogg Vorbis, WAV)
#ifndef VW_TAGS_H
#define VW_TAGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char           title[160];
    char           artist[128];
    char           album[128];
    char           genre[64];
    int            track_no;
    int            year;
    int            duration_ms;   // -1 when it cannot be determined cheaply
    unsigned char *art_data;      // malloc'ed embedded picture, may be NULL
    size_t         art_size;
    char           art_mime[24];
} VwTagInfo;

// Reads tags from `path`. The struct is zeroed first. Always returns true for a
// readable file (fields may stay empty); returns false only if it cannot open.
// The caller owns art_data and must free() it.
bool tags_read(const char *path, VwTagInfo *out);
void tags_free(VwTagInfo *info);

// Cheap duration probe for formats whose decoder is not opened yet.
int tags_duration_ms(const char *path);

#endif

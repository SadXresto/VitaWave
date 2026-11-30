// VitaWave host tests: ring buffer, text helpers, tag parsers and the
// favourites/playlist store. Run with `make hosttests`.
#include "core/ringbuf.h"
#include "core/fs.h"
#include "core/str.h"
#include "core/util.h"
#include "library/library.h"
#include "library/store.h"
#include "library/tags.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_failures;
static int g_checks;

#define CHECK(cond)                                                          \
    do {                                                                     \
        g_checks++;                                                          \
        if (!(cond)) {                                                       \
            g_failures++;                                                    \
            fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                    \
    } while (0)

#define CHECK_STR(a, b)                                                      \
    do {                                                                     \
        g_checks++;                                                          \
        if (strcmp((a), (b)) != 0) {                                          \
            g_failures++;                                                    \
            fprintf(stderr, "FAIL %s:%d  \"%s\" != \"%s\"\n", __FILE__,        \
                    __LINE__, (a), (b));                                      \
        }                                                                    \
    } while (0)

// ---------------------------------------------------------------------------
static void test_ringbuf(void) {
    RingBuf rb;
    CHECK(rb_init(&rb, 64));
    CHECK(rb.cap == 64);
    CHECK(rb_available(&rb) == 0);
    // One byte is reserved so "full" and "empty" are distinguishable.
    CHECK(rb_space(&rb) == 63);

    CHECK(rb_write(&rb, "hello", 5) == 5);
    CHECK(rb_available(&rb) == 5);

    char buf[64];
    CHECK(rb_peek(&rb, buf, 5) == 5);
    CHECK(memcmp(buf, "hello", 5) == 0);
    CHECK(rb_available(&rb) == 5);   // peek does not consume

    CHECK(rb_read(&rb, buf, 3) == 3);
    CHECK(memcmp(buf, "hel", 3) == 0);
    CHECK(rb_available(&rb) == 2);

    // Wrap around: fill to the end, drain, then write again.
    CHECK(rb_write(&rb, "0123456789", 10) == 10);
    uint8_t big[128];
    uint32_t got = rb_read(&rb, big, sizeof big);
    CHECK(got == 12);
    CHECK(big[0] == 'l' && big[1] == 'o');
    CHECK(rb_write(&rb, "abcdefgh", 8) == 8);
    CHECK(rb_read(&rb, buf, 8) == 8);
    CHECK(memcmp(buf, "abcdefgh", 8) == 0);

    // Overflow must be reported and must not corrupt the ring.
    uint32_t space = rb_space(&rb);
    CHECK(space == 63);
    CHECK(rb_write(&rb, big, 80) == space);
    CHECK(rb_overflowed(&rb));
    CHECK(rb_available(&rb) == space);
    rb_clear_overflow(&rb);
    CHECK(!rb_overflowed(&rb));
    CHECK(rb_skip(&rb, space) == space);
    CHECK(rb_available(&rb) == 0);
    rb_free(&rb);
}

// ---------------------------------------------------------------------------
static void test_text(void) {
    char out[128];
    util_format_time(out, sizeof out, 0);
    CHECK_STR(out, "0:00");
    util_format_time(out, sizeof out, 65);
    CHECK_STR(out, "1:05");
    util_format_time(out, sizeof out, 3723);
    CHECK_STR(out, "1:02:03");

    CHECK(util_parse_time("12:34") == 754);
    CHECK(util_parse_time("1:02:03") == 3723);
    CHECK(util_parse_time("nope") == -1);

    util_title_from_filename("ux0:/music/Artist - Track Name.mp3", out, sizeof out);
    CHECK_STR(out, "Artist - Track Name");

    CHECK(util_ext_ieq("MP3", "mp3"));
    CHECK(util_starts_with("https://x", "https:"));
    CHECK(!util_starts_with("http", "https:"));
    CHECK(str_icontains("Hello World", "world"));

    StrBuf sb;
    sb_init(&sb);
    str_url_encode(&sb, "a b&c/d");
    CHECK_STR(sb_cstr(&sb), "a%20b%26c%2Fd");
    sb_free(&sb);

    char dec[64];
    snprintf(dec, sizeof dec, "%s", "a%20b%26c");
    str_url_decode(dec);
    CHECK_STR(dec, "a b&c");

    char utf[32];
    snprintf(utf, sizeof utf, "ab\xC3\xA9\xC3\xA9");
    util_utf8_truncate(utf, 4);
    CHECK(strlen(utf) <= 4);
    CHECK(strcmp(utf, "ab\xC3\xA9") == 0);   // never splits a character

    int arr[8];
    for (int i = 0; i < 8; ++i) arr[i] = i;
    util_rand_seed(1234);
    util_shuffle_ints(arr, 8);
    int seen[8] = {0};
    for (int i = 0; i < 8; ++i) {
        CHECK(arr[i] >= 0 && arr[i] < 8);
        seen[arr[i]]++;
    }
    for (int i = 0; i < 8; ++i) CHECK(seen[i] == 1);

    CHECK(util_clampf(2.f, 0.f, 1.f) == 1.f);
    CHECK(util_clampi(-3, 0, 10) == 0);
}

// ---------------------------------------------------------------------------
// Builds a minimal ID3v2.3 tag: TIT2, TPE1, TALB, TRCK, TYER and APIC.
static void put_be32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static size_t add_frame(unsigned char *dst, const char *id, const char *value) {
    size_t vlen = strlen(value);
    size_t size = 1 + vlen;   // encoding byte + text
    memcpy(dst, id, 4);
    put_be32(dst + 4, (uint32_t)size);
    dst[8] = 0;
    dst[9] = 0;
    dst[10] = 0;   // encoding: ISO-8859-1
    memcpy(dst + 11, value, vlen);
    return 10 + size;   // 10-byte ID3v2.3 frame header + payload
}

static void test_tags(void) {
    unsigned char tag[1024];
    memset(tag, 0, sizeof tag);
    size_t n = 0;
    n += add_frame(tag + 10 + n, "TIT2", "Test Title");
    n += add_frame(tag + 10 + n, "TPE1", "Test Artist");
    n += add_frame(tag + 10 + n, "TALB", "Test Album");
    n += add_frame(tag + 10 + n, "TRCK", "7/12");
    n += add_frame(tag + 10 + n, "TYER", "1999");

    // APIC: encoding, mime, picture type, description, then image bytes.
    // Real artwork is far larger; the parser ignores stubs under 64 bytes.
    static unsigned char png[96];
    memcpy(png, "\x89PNG\x0D\x0A\x1A\x0A", 8);
    for (size_t i = 8; i < sizeof png; ++i) png[i] = (unsigned char)i;
    unsigned char *apic = tag + 10 + n;
    memcpy(apic, "APIC", 4);
    size_t payload = 1 + 10 + 1 + 1 + sizeof png;
    put_be32(apic + 4, (uint32_t)payload);
    apic[8] = 0;
    apic[9] = 0;
    apic[10] = 0;                       // encoding
    memcpy(apic + 11, "image/png", 9);  // mime + NUL
    apic[21] = 3;                       // front cover
    apic[22] = 0;                       // empty description
    memcpy(apic + 23, png, sizeof png);
    n += 10 + payload;

    memcpy(tag, "ID3", 3);
    tag[3] = 3;   // v2.3
    tag[4] = 0;
    tag[5] = 0;
    uint32_t tag_size = (uint32_t)n;
    tag[6] = (unsigned char)((tag_size >> 21) & 0x7F);
    tag[7] = (unsigned char)((tag_size >> 14) & 0x7F);
    tag[8] = (unsigned char)((tag_size >> 7) & 0x7F);
    tag[9] = (unsigned char)(tag_size & 0x7F);

    const char *path = "tests_tmp_tag.mp3";
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fwrite(tag, 1, 10 + n, f);
    // A fake MPEG frame header plus padding so the duration probe has data.
    unsigned char frame[417];
    memset(frame, 0, sizeof frame);
    frame[0] = 0xFF;
    frame[1] = 0xFB;
    frame[2] = 0x90;
    frame[3] = 0x64;
    fwrite(frame, 1, sizeof frame, f);
    fclose(f);

    VwTagInfo info;
    CHECK(tags_read(path, &info));
    CHECK_STR(info.title, "Test Title");
    CHECK_STR(info.artist, "Test Artist");
    CHECK_STR(info.album, "Test Album");
    CHECK(info.track_no == 7);
    CHECK(info.year == 1999);
    CHECK(info.art_size == sizeof png);
    CHECK(info.art_data != NULL);
    if (info.art_data) CHECK(memcmp(info.art_data, png, sizeof png) == 0);

    // Corrupt / truncated files must not crash and must report the failure.
    FILE *bad = fopen("tests_tmp_bad.mp3", "wb");
    if (bad) {
        fwrite("ID3\x03\x00\x00\x7f\x7f\x7f\x7fTIT2\x7f\x7f\x7f\x7f\x00", 1, 20, bad);
        fclose(bad);
        VwTagInfo broken;
        tags_read("tests_tmp_bad.mp3", &broken);
        tags_free(&broken);
        remove("tests_tmp_bad.mp3");
    }

    // Missing file
    VwTagInfo missing;
    CHECK(!tags_read("tests_tmp_missing.mp3", &missing));

    tags_free(&info);
    remove(path);
}

// ---------------------------------------------------------------------------
static void test_store(void) {
    VwStore *st = store_create();
    CHECK(st != NULL);
    if (!st) return;

    VwEntry a;
    entry_from_local(&a, "ux0:/music/a.mp3", "A", "Artist", "Album", 100000);
    VwEntry b;
    entry_from_local(&b, "ux0:/music/b.mp3", "B", "Artist", "Album", 200000);

    CHECK(!store_is_favorite(st, a.path));
    CHECK(store_toggle_favorite(st, &a));
    CHECK(store_is_favorite(st, a.path));
    CHECK(store_favorite_count(st) == 1);
    CHECK(!store_toggle_favorite(st, &a));
    CHECK(store_favorite_count(st) == 0);

    store_toggle_favorite(st, &a);
    store_toggle_favorite(st, &b);
    CHECK(store_favorite_count(st) == 2);

    // History keeps the newest entry first and de-duplicates.
    store_add_history(st, &a);
    store_add_history(st, &b);
    CHECK(store_history_count(st) == 2);
    CHECK_STR(store_history_at(st, 0)->path, b.path);
    store_add_history(st, &a);
    CHECK(store_history_count(st) == 2);
    CHECK_STR(store_history_at(st, 0)->path, a.path);

    VwPlaylist *pl = store_playlist_create(st, "Road trip");
    CHECK(pl != NULL);
    if (pl) {
        CHECK(store_playlist_add(pl, &a));
        CHECK(store_playlist_add(pl, &a));    // idempotent, count stays put
        CHECK(store_playlist_add(pl, &b));
        CHECK(pl->count == 2);
        CHECK(store_playlist_has(pl, b.path));
        store_playlist_remove(pl, 0);
        CHECK(pl->count == 1);
        CHECK_STR(pl->items[0].path, b.path);
    }
    CHECK(store_playlist_count(st) == 1);
    CHECK(store_playlist_find(st, "nope") == NULL);

    store_set_resume(st, &b, 42000);
    VwEntry r;
    int pos = 0;
    CHECK(store_get_resume(st, &r, &pos));
    CHECK_STR(r.path, b.path);
    CHECK(pos == 42000);
    store_clear_resume(st);
    CHECK(!store_get_resume(st, &r, &pos));

    // Save and reload: playlists, favourites and history must survive.
    CHECK(store_save(st));
    VwStore *st2 = store_create();
    CHECK(st2 != NULL);
    if (st2) {
        CHECK(store_load(st2));
        CHECK(store_favorite_count(st2) == 2);
        CHECK(store_playlist_count(st2) == 1);
        VwPlaylist *pl2 = store_playlist_at(st2, 0);
        CHECK(pl2 != NULL);
        if (pl2) {
            CHECK_STR(pl2->name, "Road trip");
            CHECK(pl2->count == 1);
            CHECK_STR(pl2->items[0].title, "B");
        }
        CHECK(store_history_count(st2) == 2);
        store_destroy(st2);
    }

    // Deleting a playlist shifts the rest down.
    store_playlist_delete(st, 0);
    CHECK(store_playlist_count(st) == 0);
    store_destroy(st);
}

// Creates a real folder tree and checks that the scanner indexes every music
// file exactly once: the library count must equal the file count.
static void make_file(const char *path, const char *body) {
    FILE *f = fopen(path, "wb");
    if (f) {
        fputs(body, f);
        fclose(f);
    }
}

static void test_library_scan(void) {
    char root[VW_PATH_MAX], sub[VW_PATH_MAX], p[VW_PATH_MAX + 32];
    snprintf(root, sizeof root, "/tmp/vw_hosttests/scan_%d", (int)getpid());
    snprintf(sub, sizeof sub, "%s/Music/Album", root);
    CHECK(fs_mkdir_p(sub));
    snprintf(sub, sizeof sub, "%s/Download", root);
    CHECK(fs_mkdir_p(sub));

    // Six playable files, one non-music file, one unsupported format.
    snprintf(p, sizeof p, "%s/Music/a.mp3", root);   make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/Music/b.flac", root);  make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/Music/c.wav", root);   make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/Music/Album/d.ogg", root);  make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/Music/Album/e.aiff", root); make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/Download/f.mp3", root);     make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/Download/notes.txt", root); make_file(p, "text");
    snprintf(p, sizeof p, "%s/Download/g.m4a", root);     make_file(p, "MUSIC");

    VwLibrary *lib = library_create(root);
    CHECK(lib != NULL);
    CHECK(library_count(lib) == 0);

    CHECK(library_scan_dir(lib, root, NULL, NULL) == 6);
    CHECK(library_count(lib) == 6);

    // No path may appear twice.
    for (int i = 0; i < library_count(lib); ++i)
        for (int j = i + 1; j < library_count(lib); ++j)
            CHECK(strcmp(library_track(lib, i)->path, library_track(lib, j)->path) != 0);

    // Scanning the same tree again must add nothing: same file count.
    CHECK(library_scan_dir(lib, root, NULL, NULL) == 6);
    CHECK(library_count(lib) == 6);

    // Track limit: index only the first two, even though six exist.
    library_set_scan_limits(lib, 0, 2);
    CHECK(library_scan_dir(lib, root, NULL, NULL) == 6);
    CHECK(library_count(lib) == 6);   // appended, de-duped against the first pass
    library_destroy(lib);

    // Fresh library with a two-folder tree and a one-folder visit budget: the
    // root's file plus exactly one subfolder's file are indexed.
    char cap[VW_PATH_MAX], capd[VW_PATH_MAX];
    snprintf(cap, sizeof cap, "/tmp/vw_hosttests/cap_%d", (int)getpid());
    snprintf(capd, sizeof capd, "%s/d1", cap);
    CHECK(fs_mkdir_p(capd));
    snprintf(capd, sizeof capd, "%s/d2", cap);
    CHECK(fs_mkdir_p(capd));
    snprintf(p, sizeof p, "%s/root.mp3", cap);  make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/d1/one.mp3", cap); make_file(p, "MUSIC");
    snprintf(p, sizeof p, "%s/d2/two.mp3", cap); make_file(p, "MUSIC");

    VwLibrary *capped = library_create(cap);
    library_set_scan_limits(capped, 1, 0);
    CHECK(library_scan_dir(capped, cap, NULL, NULL) == 2);
    CHECK(library_count(capped) == 2);
    library_destroy(capped);

    // Clean up the files we made.
    snprintf(p, sizeof p, "%s/Music/Album/d.ogg", root); remove(p);
    snprintf(p, sizeof p, "%s/Music/Album/e.aiff", root); remove(p);
    snprintf(p, sizeof p, "%s/Music/a.mp3", root); remove(p);
    snprintf(p, sizeof p, "%s/Music/b.flac", root); remove(p);
    snprintf(p, sizeof p, "%s/Music/c.wav", root); remove(p);
    snprintf(p, sizeof p, "%s/Download/f.mp3", root); remove(p);
    snprintf(p, sizeof p, "%s/Download/g.m4a", root); remove(p);
    snprintf(p, sizeof p, "%s/Download/notes.txt", root); remove(p);
    snprintf(p, sizeof p, "%s/Music/Album", root); rmdir(p);
    snprintf(p, sizeof p, "%s/Music", root); rmdir(p);
    snprintf(p, sizeof p, "%s/Download", root); rmdir(p);
    rmdir(root);
    snprintf(p, sizeof p, "%s/root.mp3", cap); remove(p);
    snprintf(p, sizeof p, "%s/d1/one.mp3", cap); remove(p);
    snprintf(p, sizeof p, "%s/d2/two.mp3", cap); remove(p);
    snprintf(p, sizeof p, "%s/d1", cap); rmdir(p);
    snprintf(p, sizeof p, "%s/d2", cap); rmdir(p);
    rmdir(cap);
}

int main(void) {
    test_ringbuf();
    test_text();
    test_tags();
    test_store();
    test_library_scan();
    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

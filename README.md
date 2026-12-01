# VitaWave

[![CI](https://github.com/SadXresto/VitaWave/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/SadXresto/VitaWave/actions/workflows/ci.yml)

A native music player for the PlayStation Vita (PCH-1000 / OLED, 960×544), built
with VitaSDK in C. It plays the music already on your memory card, streams legal
internet radio and independent music, and wraps both in a black/electric-blue
interface designed for the Vita's OLED panel.

```
VitaWave.vpk   <- install this with VitaShell
```

> **Project status.** The application is complete and builds into a real VPK with
> the VitaSDK cross toolchain (`make`). The parsing, storage and buffering logic
> is covered by host-side tests (`make hosttests`, 135 checks). The UI, audio
> output, decoding and networking have **not** been run on physical Vita
> hardware, because none is available in this build environment. Treat the first
> launch as a beta test: everything listed as "supported" below is implemented
> and compiles, nothing is a placeholder.

---

## 1. What it does

### Offline playback (works with no network at all)

* Scans the whole console (`ux0:`, `uma0:`, `imc0:`, `xmc0:`) recursively, skipping system
  folders, and indexes every supported file wherever it lives.
* Formats: **MP3**/**MP2**, **FLAC**, **WAV** (PCM 8/16/24/32-bit and float),
  **Ogg Vorbis**, **AIFF/AIFC** (big- and little-endian PCM).
* Songs, albums and artists views, search, favourites, custom playlists.
* Shuffle, repeat off/all/one, seek, volume, previous/next.
* Reads ID3v2.2/2.3/2.4 and ID3v1 tags (title, artist, album, track, year,
  genre) plus embedded cover art; falls back to `cover.jpg` / `folder.jpg`
  sitting next to the track.
* Remembers a resume point and a "recently played" list across restarts.
* A corrupt or unsupported file produces an error message and moves on; the
  decoder never takes the UI down with it.

### Online music (verified endpoints, no account required)

| Source | What you get | Key needed |
| --- | --- | --- |
| **Radio Browser** (`radio-browser.info`) | Tens of thousands of community radio stations, filtered to MP3 over HTTP, 10 genres (Jazz, Classical, Rock, Pop, Electronic, Chillout, Ambient, Hip-Hop, Blues, Country) | none |
| **Audius** (`api.audius.co`) | Trending tracks and search results from independent artists, with artwork | none |
| **Archive.org** | Public-domain concerts/albums; browse by topic, open an album, then play its MP3 files | none |
| **Jamendo** (`api.jamendo.com`) | Creative-Commons catalogue search | free `client_id` (Settings → Jamendo client ID) |
| **Custom URL** | Any direct MP3/stream URL you add yourself | none |

All four public sources were exercised from this environment (HTTP 200 / JSON
parsed / Audius stream URL returns `audio/mpeg`). The online layer never blocks
the UI: requests run on a small worker pool, and results are handed to the UI
thread when ready.

### Interface

Eight screens plus overlays, all navigable with the D-pad, stick, triggers and
touch:

* **Home** – now playing / resume hero, library and favourites shortcuts, radio
  shortcut, recently played.
* **Online Music** – section chips, genre drill-down, album drill-down, loading
  and offline states.
* **Library** – Songs / Albums / Artists / Downloads, album and artist detail views.
  The Downloads view gathers files that arrived through a download folder or the app.
* **Search** – one query across the console, Audius and radio, typed with the
  console's own keyboard dialog.
* **Playlists** – create, open, delete, remove tracks, play.
* **Favourites** – add from the library, play, remove.
* **Now Playing** – large artwork, blurred backdrop, progress/seek, transport,
  shuffle, repeat, volume, live-stream indicator.
* **Settings** – volume, repeat, shuffle, artwork quality, track numbers,
  startup scanning, rescan, Jamendo ID, custom stream URL, network/TLS status,
  library statistics.

A persistent mini player sits at the bottom of every screen; the sidebar has
the seven tabs and shows Wi-Fi and battery status.

---

## 2. Controls

| Input | Action |
| --- | --- |
| D-pad / left stick | Move lists, change chips, adjust sliders |
| Cross | Select / play / activate |
| Circle | Back, close overlay; on Home it asks to quit |
| Square | Context action: favourite a track, remove a favourite/playlist entry, delete a playlist, refresh a source, clear search |
| Triangle | Open/close Now Playing; inside Now Playing it cycles repeat |
| START | Playback menu: shuffle, repeat, queue, add to playlist, stop |
| L / R | Previous / next track |
| Left stick ↔ | Jump between tabs (pull and hold left or right) |
| Touch | Sidebar tabs, rows, mini player, keyboard, all playback buttons, sliders |

Inside Now Playing: **Left/Right** seek ±10 s, **Up/Down** volume, **Cross**
play/pause, **Square** shuffle, **Triangle** repeat, **START** menu, **Circle**
close.

The on-screen keyboard: D-pad moves, **Cross** types, **Square** deletes,
**START** submits, **Circle** cancels.

---

## 3. Building

### Requirements

* [VitaSDK](https://vitasdk.org) (2026.08 snapshot or newer) with `VITASDK` set.
* The extra libraries, installed once with `vdpm`:

```sh
export VITASDK=/path/to/vitasdk
export PATH=$VITASDK/bin:$PATH
VDPM_NONINTERACTIVE=1 vdpm libvita2d mpg123 flac libogg libvorbis curl zlib libpng libjpeg-turbo freetype
```

`curl` must be the mbedTLS build (the default in vdpm) so HTTPS works without
OpenSSL.

If the curl package you have is the OpenSSL build (some prebuilt images ship
that instead), link it with `make TLS_LIBS="-lssl -lcrypto"`; the default links
the mbedTLS libraries.

### Build

```sh
git clone <this project> VitaWave
cd VitaWave
export VITASDK=/path/to/vitasdk
export PATH=$VITASDK/bin:$PATH
make
```

Output: `VitaWave.vpk` (title id `VITAWAVE0`, version 1.00). `make size` prints
the ELF section sizes, `make clean` removes `build/`.

`make` ends by running `tools/check_vpk.py`, which refuses to leave a VPK behind
that a real Vita would reject: every LiveArea PNG must be 8-bit indexed, sizes
must be exact, and `param.sfo` must be consistent. A 24-bit or RGBA image here
installs fine in an emulator and fails on hardware at 99% with `0x8010113D`.

If you change the LiveArea artwork, edit the masters in `assets/artwork/` and run
`make livearea` (requires Pillow), which regenerates the correctly formatted
images in `assets/pkg/sce_sys/`. Never edit the generated files by hand.

Windows users: see [BUILD-WINDOWS.md](BUILD-WINDOWS.md).

### Tests

```sh
make hosttests
```

This compiles the platform-independent modules with the host compiler and runs
135 assertions covering the ring buffer (wrap-around, overflow accounting), text
helpers (time formatting/parsing, URL encoding, UTF-8 truncation, shuffling),
ID3v2/ID3v1 parsing including embedded artwork, truncated-tag robustness, and
the favourites/playlist/history/resume store with a JSON save/load round trip,
and a real on-disk scan that checks the library count equals the music-file
count, that rescanning adds no duplicates, and that the folder budget stops the
walk. The Vita-only filesystem and logging layers are replaced by POSIX stubs.

---

## 4. Installing

Prebuilt VPKs for tagged versions are attached to the
[releases page](https://github.com/SadXresto/VitaWave/releases), each with a
`VitaWave.vpk.sha256` checksum (`sha256sum -c VitaWave.vpk.sha256`). See
[INSTALL.md](INSTALL.md) for the full walkthrough. In short: copy
`VitaWave.vpk` to the console with VitaShell, install it, and put your music
anywhere on the card — `ux0:/music/`, `ux0:/Downloads/`, a folder on `uma0:`, it
is all found. The first launch scans the console automatically; scanning can be
started again from Settings or by pressing Cross in an empty Library.

The scan is bounded so a full card always finishes: it visits at most 20,000
folders and indexes at most 30,000 tracks, and every path is de-duplicated
(case-insensitively, as FAT/exFAT are) so nothing is listed twice. The log
records `library: <dirs> dirs, <files> music files, <dupes> duplicates
dropped, <tracks> tracks indexed`, so the library count can be checked against
the card.

Application data (settings, playlists, cache, log) lives in
`ux0:/data/VitaWave/`.

Because this build has not been run on hardware, [DEVICE-TEST.md](DEVICE-TEST.md) is a
step-by-step on-device checklist (launch, scanning, playback, seeking, station and TLS
behaviour, crash handling, quitting) with the expected log line for each step.

---

## 5. Project layout

```
src/
  main.c              entry point, render loop, shutdown
  app.c/.h            shell: tabs, overlays, background jobs, playback glue
  core/               ring buffer, strings, filesystem, logging, threads, utils
  input/              buttons with key-repeat, analog stick, touchscreen
  platform/           vita2d-free platform services (net, battery, clock, paths)
  audio/
    audio_out.c       sceAudioOut port, 48 kHz stereo s16, 512-frame chunks
    decode*.c         MP3 (mpg123), FLAC, WAV, AIFF, Vorbis decoders + resampler
    player.c          queue, shuffle/repeat, seek, worker thread, ICY streams
  net/
    http.c            libcurl GET + streaming reader, redirects, ICY metadata
    task.c            3-worker task pool with UI-thread delivery
    radio.c           Radio Browser client and station filtering
    online.c          Audius, Archive.org, Jamendo, direct URLs
  library/
    tags.c            ID3v1/v2, FLAC, Vorbis-comment and WAV metadata
    library.c         scan, index, albums/artists, search, cache
    store.c           favourites, playlists, history, resume (JSON)
  settings/           persisted JSON settings
  ui/
    theme.h           colours and metrics
    draw.c            immediate-mode primitives on vita2d (triangles, arcs)
    font.c            stb_truetype atlases (Roboto 15/19/24/32 px)
    widgets.c         icons, chips, sliders, list navigation, toasts
    artwork.c         LRU artwork cache with worker decoding
    home.c, online_ui.c, library_ui.c, search_ui.c,
    playlists_ui.c, favorites_ui.c, settings_ui.c,
    now_playing.c, overlays.c
third_party/          cJSON, stb_image, stb_truetype
assets/               fonts, CA bundle, icons, LiveArea art, licences
tools/make_assets.py  regenerates the packaged PNG art
tests/                host unit tests
```

### Design notes

* **Audio path** – decoders normalise everything to 48 kHz stereo signed 16-bit.
  Decoded frames go into a lock-free ring buffer; a worker feeds
  `sceAudioOutOutput` in 512-frame chunks. Position is derived from decoded
  frames minus what is still buffered, so it stays correct through seeks.
* **Networking** – streaming uses libcurl with a bounded buffer, follows
  playlists (`.m3u`, `.pls`) and parses ICY `StreamTitle` metadata so live
  stations show the current song. All requests have timeouts and the TLS CA
  bundle is shipped in the VPK; if the console clock is clearly wrong (which
  breaks certificate validation) certificate verification is relaxed and
  Settings says so.
* **Memory discipline** – artwork textures are capped at 384 px and cached in a
  12-entry LRU; at most three artwork jobs run at once; online lists are capped
  at 24–60 entries; the tag parser refuses tags over 32 MB and artwork over
  8 MB. Response bodies are capped at 8 MB.
* **Threads** – one audio worker, three task workers, artwork decoding shares
  the task pool. The UI thread performs all GPU work.

---

## 6. Legal sources and limits

VitaWave only uses services that explicitly allow public playback:

* **Radio Browser** – community database of publicly listed streams.
* **Audius** – public API; streams are served by Audius for its own catalogue.
* **Archive.org** – items marked public; only items that expose MP3 files.
* **Jamendo** – Creative-Commons catalogue, using *your* API client ID.

There is no scraping, no DRM circumvention, no login sharing and no download of
copyrighted content. Spotify, Apple Music, YouTube and similar services are not
supported and cannot be supported: they require authenticated, DRM-protected
playback that the Vita cannot perform, and their terms forbid it.

Known technical limits, stated plainly:

* **HLS (`.m3u8`) is not supported.** Stations are filtered out rather than
  offered and failing.
* **AAC / HE-AAC streams are not supported.** Radio results are filtered to MP3.
* **Ogg Vorbis comments are not read for metadata** (the filename is used
  instead); the audio itself plays fine.
* **Gapless playback is not implemented.** Track changes have a short gap.
* **No Bluetooth or headset-button handling.**
* Album art depends on the file: embedded ID3/FLAC art, or `cover.jpg` /
  `folder.jpg` / `album.jpg` / `front.jpg` next to the track. Remote artwork is
  loaded for Audius tracks.
* Network features need a working clock for strict TLS. Without it, the app
  falls back to unverified TLS (shown in Settings) rather than failing silently.

---

## 7. Licences

VitaWave's own code is provided for you to modify freely. Bundled third-party
components and their licences are listed in
[assets/LICENSE-THIRD-PARTY.txt](assets/LICENSE-THIRD-PARTY.txt): cJSON (MIT),
stb_image / stb_truetype (public domain / MIT), Roboto (Apache 2.0), and the
Mozilla CA bundle. Decoders and HTTP are linked from VitaSDK's `vdpm` packages
(mpg123 LGPL, FLAC BSD, libvorbis BSD, libcurl MIT, mbedTLS Apache 2.0).

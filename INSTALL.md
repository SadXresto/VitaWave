# Installing VitaWave on a PS Vita

You need a Vita running **HENkaku / ensō** (or another homebrew enabler) with
**VitaShell** installed. Both PCH-1000 and PCH-2000 work; VitaWave targets
960×544 and looks best on the OLED PCH-1000.

## 1. Get the VPK onto the console

Pick whichever is convenient:

**USB (VitaShell)**

1. On the Vita, open VitaShell and press **Select** to start USB mode.
2. Connect the Vita to your PC. A drive named `PSVITA` appears.
3. Copy `VitaWave.vpk` into `ux0:/` (the root of the drive).

**FTP**

1. In VitaShell press **Select** to start FTP mode and note the address.
2. With any FTP client, upload `VitaWave.vpk` to `ux0:/`.

## 2. Install it

1. In VitaShell, navigate to `ux0:/VitaWave.vpk`.
2. Press **Cross** to install. VitaShell unpacks it and registers the bubble.
3. Return to the LiveArea. The **VitaWave** bubble is there; tap it to launch.

The first launch creates `ux0:/data/VitaWave/` for settings, playlists, caches
and the log file.

## 3. Add your music

Create the music folder and copy files into it:

```
ux0:/music/
├── Album Name/
│   ├── 01 - Track.mp3
│   ├── 02 - Track.mp3
│   └── cover.jpg
└── Another Album/
    └── ...
```

Supported files: **MP3, FLAC, WAV (PCM), Ogg Vorbis**. Sub-folders are scanned
recursively. Anything else is skipped without an error.

Tag your files (title, artist, album, track number) and embed cover art if you
want the Now Playing screen to look complete. If there is no embedded art,
VitaWave looks for `cover.jpg`, `cover.png`, `folder.jpg`, `album.jpg` or
`front.jpg` in the same folder.

## 4. First run

1. Open VitaWave. On an empty library the Home screen offers to scan.
2. Go to **Library** and press **Cross** to scan `ux0:/music`. A progress panel
   shows the running count; large libraries take a minute on a memory card.
3. When it finishes, the tracks, albums and artists appear. Scanning is cached,
   so the next launch is instant; use **Settings → Rescan music folder** after
   adding files.

## 5. Online music

Connect the Vita to Wi-Fi first (the sidebar shows the connection state).

* **Online Music → Radio** — pick a genre, then a station.
* **Audius** — trending tracks load automatically; use **Search** for names.
* **Archive.org** — pick a topic, open an album, play a track.
* **Jamendo** — needs a free client ID: create an app at
  <https://devportal.jamendo.com>, then enter the ID in
  **Settings → Jamendo client ID**.
* **Settings → Add stream URL** — play any direct MP3/HTTP stream URL.

If HTTPS fails with a certificate error, check the Vita's date and time in
**Settings → Date & Time**. TLS needs a plausible clock. VitaWave falls back to
unverified TLS when the clock is clearly wrong and says so in Settings; fix the
clock to get proper verification back.

## 6. Updating and removing

* **Update:** install a newer `VitaWave.vpk` over the old one. Music, settings
  and playlists in `ux0:/data/VitaWave/` are kept.
* **Reset settings:** delete `ux0:/data/VitaWave/settings.json` and
  `ux0:/data/VitaWave/store.json` with VitaShell, then relaunch.
* **Remove:** delete the VitaWave bubble from the LiveArea (hold the bubble,
  choose Delete) and remove `ux0:/data/VitaWave/` if you also want the data
  gone. Your music in `ux0:/music/` is never touched.

## 7. Where things live

| Path | Contents |
| --- | --- |
| `ux0:/music/` | your music (VitaWave only reads it) |
| `ux0:/data/VitaWave/settings.json` | volume, repeat, shuffle, preferences, Jamendo ID |
| `ux0:/data/VitaWave/store.json` | favourites, playlists, history, resume point |
| `ux0:/data/VitaWave/library.json` | scan cache |
| `ux0:/data/VitaWave/vitawave.log` | log; check this first if something fails |

See [TROUBLESHOOTING.md](TROUBLESHOOTING.md) for problems and
[README.md](README.md) for the controls and feature list.

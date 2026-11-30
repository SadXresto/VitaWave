# VitaWave troubleshooting

Start with the log: `ux0:/data/VitaWave/vitawave.log` in VitaShell (open it with
the file viewer, or copy it to a PC). It records startup, network failures,
decoder errors and artwork problems.

---

## The VPK fails to install (0x8010113D, 0xfffffffe, "cannot install")

The Vita validates the package before it writes anything, so one bad file makes the
install fail at the very end and rolls the whole thing back.

* **0x8010113D at ~99%** is almost always an image problem. Every PNG under
  `sce_sys/` must be an **8-bit indexed** PNG (bit depth 8, colour type 3), at the
  exact required size, with the exact required name:

  | File | Size | Format |
  | --- | --- | --- |
  | `sce_sys/icon0.png` | 128x128 | 8-bit indexed, no alpha |
  | `sce_sys/livearea/contents/bg.png` | 840x500 | 8-bit indexed, no alpha |
  | `sce_sys/livearea/contents/startup.png` | 280x158 | 8-bit indexed |

  The background is `bg.png`. `bg0.png` is not the name the Vita looks for, and a
  package containing it fails the same way (the 840x500 artwork is what matters,
  not the byte size of the PNG). Do not add `pic0.png` either unless you have
  verified the package on hardware.

  The released `VitaWave.vpk` ships correct images; if you rebuilt from source and
  replaced the artwork, run `make livearea` (it needs Pillow) and then `make`, which
  refuses to finish if any image is not installable. Compare any doubt against a
  VPK known to install on hardware: it uses `bg.png`, an 8-bit palette icon and no
  `pic0.png`. Edit the masters in
  `assets/artwork/`, never the generated files in `assets/pkg/sce_sys/`.
* **The bubble installs but nothing appears**: check the console really has custom
  firmware active (HENkaku/ensō, h-encore², or HENlo), and that **Enable Unsafe
  Homebrew** is on in HENkaku Settings. Without CFW a homebrew VPK cannot install.
* **Reinstall cleanly**: delete the old bubble first, copy the VPK again over USB or
  FTP (a half-finished FTP transfer produces a truncated zip), and install with
  VitaShell, not with Content Manager.
* **"Invalid package" / 0xfffffffe**: the transfer is truncated or `param.sfo` is
  missing from the zip. Compare the file size and SHA-256 with the published values
  and copy it again.
* Installing is firmware-independent: one VPK works on 3.60 through 3.74. The
  exploit differs (HENkaku/ensō on 3.60, h-encore² on 3.65-3.74, HENlo on 3.60-3.74),
  but the package does not.

## The bubble does not appear, or the app closes immediately

* Confirm the VPK finished installing in VitaShell — an interrupted transfer
  leaves a truncated package. Copy it again and reinstall.
* VitaWave needs HENkaku/ensō active for the session. Reboot, run the enabler,
  then launch.
* Check free space on `ux0:`. The app plus data needs roughly 12 MB.
* If the screen stays black for more than a few seconds, the log will say which
  subsystem failed (`sceAudioOutOpenPort`, `vita2d_init`, font load).

## "No music found" / the library stays empty

* Files must be under `ux0:/music/` — sub-folders are fine, other locations are
  not scanned.
* Supported formats only: `.mp3`, `.flac`, `.wav`, `.ogg`. Renaming a file does
  not convert it; a file with the wrong extension is skipped.
* Press **Cross** in the empty Library to scan, or **Settings → Rescan music
  folder**.
* If the scan finishes with 0 tracks, the memory card may be write-protected or
  the folder name is misspelled (`ux0:/Music` is a different folder on a
  case-sensitive filesystem).

## A track shows the filename instead of title/artist

The file has no readable ID3/FLAC tags. Re-tag it with a tool such as Mp3tag or
foobar2000. Note that Ogg Vorbis comment fields are not read (only the filename
fallback is used) — the audio still plays.

## A track fails to play or stops halfway

* The log names the decoder that refused the file. Truncated downloads and
  files with a bad frame header will fail; re-copy them.
* Very high-bitrate files decode fine, but unusual sample rates are resampled to
  48 kHz — expect a small quality change, never a crash.
* A single bad file never stops the queue: VitaWave reports the error and moves
  to the next track.

## No sound, but the progress bar moves

* Check the volume in **Now Playing** (Up/Down or the slider) and the system
  volume.
* Audio output is exclusive while VitaWave is in the foreground. If another
  music app was suspended, close it and relaunch VitaWave.
* If the log shows repeated `audio underrun`, the memory card is too slow for
  the file; try a lower bitrate or copy the music to `uma0:` and scan from
  there (Settings is fixed to `ux0:/music` in this version — move the folder).

## Crackling or stuttering

* Underruns are counted internally and logged. Common causes: a slow card during
  the initial scan (scanning runs on a worker, but heavy I/O still competes),
  or a very high-bitrate FLAC file.
* Streaming audio depends on Wi-Fi; the mini player shows "Buffering…" when the
  network cannot keep up. Move closer to the router or pick a lower-bitrate
  station.
* Do not run a second heavy homebrew in the background; the Vita has 512 MB of
  RAM shared by everything.

## Online sections show "No network connection"

* The sidebar Wi-Fi icon reflects the connection state. Open the Vita's
  **Settings → Network → Wi-Fi Settings** and connect.
* Some public Wi-Fi portals require a browser login; the Vita has no browser, so
  such networks cannot be used.

## "Could not load this source" / 0 results

* Press **Square** to retry; the public APIs occasionally rate-limit.
* Radio: VitaWave asks Radio Browser only for MP3 streams that passed its last
  check. HLS and AAC stations are deliberately excluded because the Vita cannot
  decode them.
* Audius and Archive.org can be slow at peak times; the request has a timeout
  and reports the failure instead of hanging the UI.
* Archive.org albums must contain MP3 files; some items only have OGG/FLAC
  originals and will report "This album has no MP3 files".

## Jamendo says it needs a client ID

Jamendo requires an application ID. Create a free app at
<https://devportal.jamendo.com>, copy the **Client ID**, then
**Settings → Jamendo client ID** and type it with the on-screen keyboard. The ID
is stored in `settings.json`; it is not a password.

## HTTPS / certificate errors, or online features fail only sometimes

Certificates need a correct console clock.

1. **Settings → Date & Time** on the Vita, enable "Set via Internet" or set it
   manually.
2. Relaunch VitaWave. Settings will show "clock OK for TLS".
3. If the clock is clearly wrong VitaWave still connects using unverified TLS
   (Settings shows the warning) — this keeps radio usable but is less secure, so
   fixing the clock is the right fix.

## Album art is missing

* Embedded art is read from ID3 (APIC) and FLAC pictures. The parser ignores
  images smaller than 64 bytes.
* Without embedded art, place `cover.jpg`, `cover.png`, `folder.jpg`,
  `album.jpg` or `front.jpg` in the album folder.
* Audius artwork is downloaded over HTTPS; without a network connection the
  placeholder icon is shown.
* Large covers are downscaled to 384 px. **Settings → Artwork quality** chooses
  between the small and large source image where the service offers both.

## Playlists or favourites disappeared

They live in `ux0:/data/VitaWave/store.json`. If that file is corrupt (for
example after pulling the card during a write) VitaWave starts with empty lists
rather than crashing. Writes are atomic (temporary file + rename), so a corrupt
file is rare. Keep a backup copy of the folder if your lists matter.

## Controls feel wrong / a button does nothing

* Lists use the D-pad or the left stick; the stick pulled far left or right
  switches tabs.
* **Square** is context-sensitive: favourite in the Library, remove in
  Favourites/Playlists, refresh in Online, clear in Search.
* **Triangle** always opens Now Playing; inside it, Triangle cycles repeat.
* **START** opens the playback menu. On the Search screen START opens the
  keyboard.
* Touch targets are scaled from the Vita's 1920×1088 touch panel; tap firmly and
  slightly inside the drawn control.

## Reporting a problem

Include the model (PCH-1000/2000), firmware, whether HENkaku or ensō is used,
the steps to reproduce, and the last ~50 lines of `vitawave.log`.

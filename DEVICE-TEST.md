# VitaWave — on-device test checklist

VitaWave has been built, packaged and host-tested, but it has **never been run on a
Vita**. This checklist is the missing verification step. Work through it on real
hardware and record the result of each item; anything that fails here is a real bug
that the host tests cannot catch.

The checklist is ordered so that a failure in one section rarely blocks the next.
Every step states what you should see on screen, what should appear in the log, and
what counts as a pass.

---

## 0. Before you start

### You need

- PCH-1000 (OLED) or PCH-2000 running HENkaku/Enso, with VitaShell installed.
- A memory card with at least a few hundred MB free.
- `VitaWave.vpk` from this folder.
- A PC with a USB cable (or FTP through VitaShell).
- The console clock set to the **correct date and time** (TLS fails on a badly
  wrong clock; see §10).
- Wi-Fi that the console can actually reach (test the browser first).
- Test audio, described in §4.

### How the log works

- Path: `ux0:/data/VitaWave/vitawave.log`
- Format: `[<ms>] <level> <message>`, levels `I` (info), `W` (warning), `E` (error).
  The timestamp is milliseconds since the app started, not wall-clock time.
- The file is appended to. When it passes 512 KB it is rotated to
  `vitawave.log.old` (the previous `.old` is deleted).
- Each session writes at most 4000 lines, then appends
  `(log line budget reached; further lines suppressed)`. Read the log after each
  section rather than at the very end of a long session.
- Each launch begins with `---- VitaWave 1.0 started ----`, which is a convenient
  marker between test runs.

Data files next to the log, useful when a test asks you to reset state:

| File | Contents |
| --- | --- |
| `settings.json` | volume, repeat, shuffle, last tab, scan-on-start, track numbers, artwork quality, Jamendo client ID |
| `state.json` | favourites, playlists, history, last playback position |
| `library.cache` | scanned index (delete to force a full rescan) |
| `vitawave.log` | this log |

To reset everything, quit the app and delete the whole `ux0:/data/VitaWave` folder.

Copying the log off the console: in VitaShell, highlight `vitawave.log`, press
Triangle → Copy, then paste into `uma0:`/`ux0:` or use USB/FTP to the PC.

### What is *not* a bug

Do not file these, they are documented limits (see `README.md`):

- HLS (`.m3u8`) stations are filtered out on purpose.
- AAC / AAC+ streams are not decodable (MP3 only for radio).
- Ogg Vorbis *comments* are not read, so Vorbis files may show filename-based titles.
- No gapless playback between tracks.
- Jamendo needs a client ID that you create yourself; without one the screen only
  explains this.
- Artwork is only fetched for online items and local cover images; there is no
  bundled artwork database.

### Quick smoke test (10 minutes)

If you only have ten minutes, do §1, §3 (small folder), §5 (one MP3), §8 (one
corrupt file) and §12. That covers launch, scanning, playback, crash-safety and
shutdown — the five things most likely to be wrong on hardware.

---

## 1. Install and first launch

**Steps**

1. Copy `VitaWave.vpk` to the memory card, open it in VitaShell and install.
2. Launch VitaWave from the LiveArea.
3. Watch the screen from the moment it appears; do not press anything for 15 s.

**Expect**

- LiveArea shows the VitaWave icon and background, no broken-image placeholders.
- The app opens directly to Home (or the last tab used, on later runs).
- Seven icon tabs down the left side, all fully visible, none clipped at the bottom.
- Home shows a hero area, three stat cards and a "Recent" list.
- No error dialog, no black screen, no hang. If the audio port cannot be opened the
  app deliberately shows a full-screen fatal message instead of running silently.

**Log — should contain, in this order**

```
---- VitaWave 1.0 started ----
VitaWave starting
audio out ready: 48000 Hz, 512 frame chunks, volume 85%
player ready
http: ready (verifying certificates)
```

- `http: ready (verification disabled)` on a *first* launch is a finding: the TLS
  fallback fired before you asked for anything.
- `library: cache loaded (N tracks)` appears on later launches.
- With an empty index the app starts a scan by itself and ends the log with the
  summary line described in §3.
- On a fatal start you will see `fatal: <message>` and `sceAudioOutOpenPort failed:
  0x........` — record the hex code.

**Pass:** app reaches Home, all seven tabs visible, the five log lines above present.

---

## 2. Controls and touch sanity

**Steps**

1. Tap each of the seven sidebar icons in turn.
2. Tap one icon twice quickly.
3. Pull the left stick fully left, then fully right, and hold.
4. Press Cross, Circle, Square, Triangle, START, L and R once each on Home.
5. Tap a Settings row and then a sidebar icon; watch which one takes the focus.

**Expect**

- Each tap switches to exactly one tab — no double navigation, no echo.
- Stick left/right steps through tabs with a short repeat delay, and does not skip
  two tabs per flick.
- Circle on Home opens the "Quit VitaWave?" dialog with **Quit** preselected;
  Circle again cancels it. On other tabs, Circle returns to Home.
- Triangle opens Now Playing from anywhere; START opens the Playback menu.
- Touch and buttons never both act on the same press (a tap on the sidebar must not
  also move a list selection).

**Log:** nothing new is required here. Warnings or errors during pure navigation are
a finding.

**Pass:** every input does exactly one thing, no stuck focus, no double action.

---

## 3. First scan (whole console, with count verification)

This build scans every storage device, not one folder: `ux0:`, `uma0:`, `imc0:`,
`xmc0:`. It prunes system folders (`app`, `appmeta`, `sys`, `priv`, `kd`,
`registry`, `license`, `tmp`, `update`, `bgdl`, `sce_sys`, `cache`, `SAVEDATA`,
`GAME`, `ISO`, `WEBKIT`), ignores hidden entries (names starting with `.`), and
stops descending more than nine folder levels below each root.

Start with a **small** folder (5–10 files, one subfolder) so a scan bug is cheap to
reproduce; repeat with the real card once that passes.

**Steps**

1. Copy the files anywhere reachable on `ux0:` (or `ux0:/data/VitaWave/downloads/`).
2. In VitaShell delete `ux0:/data/VitaWave/library.cache` so the next scan is a full
   walk, then launch VitaWave.
3. In Settings, select **Rescan music folder** and press Cross.
4. Watch the progress line; press Down and navigate the rest of the UI while it runs.
5. Open Settings again mid-scan and look at the **Library** row.
6. Let it finish, then check Library, the Home card and the toast.

**Expect**

- Settings shows `Scanning... N` with a rising count and the current title.
- The rest of the UI stays responsive: tabs switch, Now Playing opens, the app does
  not freeze or stutter for seconds at a time.
- While scanning, the Library row says `Scanning...` instead of track counts (this
  guards against reading the index mid-scan), and Home's library card shows `...`.
- The scan ends with the toast `Library ready: N tracks`, and N is the same number
  in Settings → Library, on Home's library card and on the Library **Songs** chip.
- `.mp3`, `.mp2`, `.mpga`, `.flac`, `.wav`, `.wave`, `.ogg`, `.oga`, `.aif`,
  `.aiff` are indexed; `.m4a`, `.aac`, `.opus`, `.wma` are not (expected).

**Log — one `walked` line per device that exists, then one summary line**

```
library: walked ux0: (3581 dirs, 2140 tracks so far)
library: 4102 dirs, 2160 music files, 0 duplicates dropped, 2160 tracks indexed
```

A console that only has `ux0:` prints one `walked` line; a missing device prints
none. The second line is the one to check, and it is arithmetic:

| Field | Meaning |
| --- | --- |
| `4102 dirs` | sub-folders actually entered, all devices together (roots and pruned folders are not counted) |
| `2160 music files` | files with a playable extension the walk saw, duplicates included |
| `0 duplicates dropped` | paths indexed twice and removed again (compared case-insensitively, so Fat/exFAT case differences count) |
| `2160 tracks indexed` | final library size, i.e. `library_count()` |

**`music files - duplicates dropped` must equal `tracks indexed`.** If it does not,
the code says so itself — that line is a real bug, report it:

```
library: count mismatch (2160 seen - 0 dropped != 2159)
```

Rule out these before calling a difference a bug:

- `... (scan cap reached)` at the end of the summary line means the walk stopped at
  its budget of 20,000 folders or 30,000 tracks. The arithmetic still holds, but the
  library is deliberately short of the card's real total.
- The same audio at two **different** paths is not a duplicate: a song copied to both
  `ux0:/music/` and `uma0:/music/` is indexed twice, on purpose.
- Files inside a pruned or hidden folder, or deeper than nine levels, are not
  counted. A PC-side count has to apply the same rules.

**Counting the real total on a PC** (card mounted by USB or FTP; run in the mounted
root, macOS/Linux/Git Bash):

```bash
find . -type f \( -iname '*.mp3' -o -iname '*.mp2' -o -iname '*.mpga' \
  -o -iname '*.flac' -o -iname '*.wav' -o -iname '*.wave' -o -iname '*.ogg' \
  -o -iname '*.oga' -o -iname '*.aif' -o -iname '*.aiff' \) \
  -not -path '*/app/*' -not -path '*/appmeta/*' -not -path '*/sys/*' \
  -not -path '*/priv/*' -not -path '*/kd/*' -not -path '*/registry/*' \
  -not -path '*/license/*' -not -path '*/tmp/*' -not -path '*/update/*' \
  -not -path '*/bgdl/*' -not -path '*/sce_sys/*' -not -path '*/cache/*' \
  -not -path '*/SAVEDATA/*' -not -path '*/GAME/*' -not -path '*/ISO/*' \
  -not -path '*/WEBKIT/*' | wc -l
```

PowerShell, for the same check on Windows (adjust `X:\`):

```powershell
(Get-ChildItem X:\ -Recurse -File |
  Where-Object {
    $_.Extension -match '^\.(mp3|mp2|mpga|flac|wav|wave|ogg|oga|aif|aiff)$' -and
    $_.Name -notmatch '^\.' -and
    $_.FullName -notmatch '\\(app|appmeta|sys|priv|kd|registry|license|tmp|update|bgdl|sce_sys|cache|SAVEDATA|GAME|ISO|WEBKIT)\\' }
).Count
```

A PC count higher than `tracks indexed` with no cap line points at a walk bug; a
lower count usually means the PC did not see what the console did (card not mounted,
or a folder the pruner skips by name).

**Rescan twice, then relaunch**

Rescan again without touching the card: `tracks indexed` must be **identical**. A
number that grows per rescan is exactly the duplicate bug this build prevents. Then
quit, relaunch, and check:

```
library: cache loaded (2160 tracks)
```

It must equal the scanned number. `library: cache had N duplicate path(s)` means the
cache held repeated paths from an older build; they are removed and N is how many
went, so the loaded count can be lower — that is the fix working, not lost tracks.

**Pass:** `music files - duplicates dropped == tracks indexed`, that number matches
the PC count when no cap fired, the on-screen counts agree, a second rescan changes
nothing, and the cached count on relaunch matches.

---

## 4. Test material to have ready

Copy these into `ux0:/music` before §5–§8:

- one MP3 with full tags and embedded cover art;
- one MP3 with no tags at all;
- one FLAC (44.1 kHz, 16-bit, stereo);
- one WAV (PCM 16-bit);
- one Ogg Vorbis;
- one long file (10+ minutes) for seeking;
- **corrupt set** in a subfolder `ux0:/music/broken/`: a text file renamed to
  `fake.mp3`, a 0-byte `empty.mp3`, a truncated MP3 (copy the first 40 KB of a real
  one), a `.ogg` that is really an MP3, and a `.wav` that is really text.

Note their exact filenames so you can match log lines to files.

**Pass:** you can name which file produced which log line later.

---

## 5. Local playback

**Steps** (repeat 1–6 for MP3, FLAC, WAV, Vorbis)

1. Library → select the file → Cross.
2. Let it play for at least 20 s.
3. Check the title, artist, album and cover on the mini player and in Now Playing
   (Triangle).
4. Press Cross in Now Playing to pause, wait 3 s, press again to resume.
5. Press L and R to move between queue entries.
6. Return to Library and play something else while the first is playing.

**Expect**

- Audio starts within a second or two, stereo, no crackle, no pitch shift, correct
  speed.
- Time counter advances at real time and matches the audio you hear; the total
  duration is right (or `--:--` if the file has no duration metadata).
- Pause/resume is immediate with no click that sounds like a broken buffer.
- L/R switch tracks cleanly; playing a new file while another plays replaces the
  queue without a stutter or a doubled stream.
- The MP3 with no tags shows the filename (underscores turned into spaces) and
  `Unknown Artist`.
- Unknown-cover files show the placeholder artwork, never a stretched or corrupted
  texture.

**Log**

```
player: playing ux0:/music/<file>
flac: ux0:/music/<file> 44100 Hz 2 ch 16 bit     (FLAC only)
```

MP3 and WAV are quiet on success. Any of these means the corresponding file failed
to open — record the filename and message:

```
mpg123_open(ux0:/music/<file>): <reason>
flac init failed (<code>): <path>
vorbis: not an Ogg Vorbis file: <path>
vorbis: unsupported stream in <path>
wav: unsupported layout in <path> (fmt=.. bits=.. ch=.. rate=..)
decoder: cannot open <path>
```

**Pass:** all four formats play at correct pitch and speed; no crash, no silence
with a running timer.

---

## 6. Seeking, volume, repeat, shuffle

**Steps**

1. Play the 10-minute file. In Now Playing press Right ten times, then Left ten
   times.
2. Seek close to the end and let it finish.
3. Seek while paused, then resume.
4. Press Up/Down for volume; note the percentage in the UI and in Settings.
5. START → Shuffle On, then L/R several times.
6. START → Repeat all, then Repeat one; let a track end.
7. Tap the progress bar and the volume slider on the touchscreen.

**Expect**

- Each Left/Right press moves the position by 10 s, and the bar plus the timer both
  jump to the new position.
- Audio after a seek is the audio from that position — no desync where the timer
  says 4:00 but you hear 1:00.
- Seeking to the end stops at the end rather than hanging or replaying from 0.
- Seeking while paused leaves it paused at the new position; resuming plays from
  there.
- Volume steps are 5 %, applied immediately, and persist into Settings and across
  restarts.
- Shuffle changes the order of L/R navigation; Repeat one restarts the same track;
  Repeat all moves to the next at the end.
- Tapping the bar/slider seeks or sets volume (tap, not drag — dragging is not part
  of this build).

**Log:** nothing required. On a seek failure you may see:

```
mpg123_seek failed: <reason>
flac seek failed
```

Those are findings if the file is a healthy MP3/FLAC.

**Pass:** every seek lands where the UI says it does; volume and repeat behave.

---

## 7. Favourites, playlists, history, resume

**Steps**

1. In Library press Square on a track → add to favourites; open Favourites.
2. In Playlists select **New playlist** and give it a name; then start a track and use
   START → **Add to playlist** to put two tracks in it; play the playlist.
3. Delete one track from the playlist.
4. Play three different tracks so history fills.
5. Pause halfway through a track, note the position, then quit via §12 and relaunch.
6. On Home, use the resume card.

**Expect**

- Favourite toggles reflect immediately in both Library and Favourites.
- Playlist contents persist and play in the listed order.
- History appears on Home, most recent first.
- After relaunch the Home card offers the track and timestamp you left off at, and
  Cross resumes from that position (within a second or two).
- The app never shows an empty Favourites/Playlists screen after restart when items
  exist.

**Log**

```
store loaded: 3 favourites, 1 playlists, 3 history
```

Counts here are from `state.json`; they must match what you created. A line
`store: <path> is not valid JSON, starting empty` means the state file was damaged —
record it, that is a data-loss bug.

**Pass:** everything survives a quit and relaunch.

---

## 8. Corrupt and unsupported files (crash test)

This is the most important stability test: the requirement is *never crash on a
bad file*.

**Steps**

1. Rescan so `ux0:/music/broken/` is indexed (the `.mp3`/`.ogg`/`.wav` names are
   enough; the text file is indexed too).
2. Play each broken file in turn: `fake.mp3`, `empty.mp3`, the truncated MP3, the
   mislabelled `.ogg`, the fake `.wav`.
3. After each failure, immediately play a healthy file.
4. Scroll quickly through Library while a broken file is failing.
5. Leave a broken file "playing" for 30 s.

**Expect**

- Each broken file produces a toast/error line in the player panel, the queue either
  skips to the next item or stops — and the app keeps running.
- The UI never freezes, the audio thread never hangs, no `C2-12828-1` crash screen.
- A healthy file played afterwards starts normally (a failed file must not poison the
  decoder or the audio port).
- No repeated error spam that fills the log thousands of times per second.

**Log** (examples; one or two lines per bad file is fine, hundreds is a finding)

```
decoder: cannot open ux0:/music/broken/empty.mp3
mpg123_open(ux0:/music/broken/fake.mp3): <reason>
mpg123_read: <reason>
vorbis: not an Ogg Vorbis file: ux0:/music/broken/mislabelled.ogg
wav: unsupported layout in ux0:/music/broken/fake.wav (fmt=..)
```

**Pass:** all five broken files fail gracefully, app still usable, no crash.

---

## 9. Online: radio, Audius, Archive.org, Jamendo

Connect Wi-Fi first and confirm the console browser can load a page.

**Steps**

1. Online Music → Radio → pick a genre chip → pick a station.
2. Let it play 60 s; press L and R to change stations; press Cross to pause/resume.
3. Switch to Audius, open a trending track, then use search.
4. Switch to Archive.org, open a topic, then an album.
5. Switch to Jamendo and read the screen.
6. From Settings → **Add stream URL**, paste an `https://` MP3 stream URL and open it.
7. Leave the Online tab while a list is still loading, then come back.

**Expect**

- Radio shows stations with names and genres; playback starts within a few seconds
  and the mini player shows the station name, not a URL.
- Pausing a live stream stops the audio immediately; resuming continues from where
  you paused, i.e. a few seconds behind the live edge (the app does not reconnect for
  a short pause). After a long pause some servers drop the connection, and you then
  get a stream error and have to pick the station again — record how long that took.
- L/R replaces the stream cleanly.
- Audius and Archive lists populate and their tracks play.
- Jamendo states that a client ID is required; pressing Cross again opens the
  keyboard and accepts an ID, and after that the lists load.
- A pasted HTTPS stream plays, and an invalid string is rejected with a clear toast.
- Leaving and re-entering the tab does not crash, duplicate downloads, or leave a
  spinner stuck forever.
- Every screen remains responsive while a request is in flight; nothing blocks the
  render loop.

**Log**

```
radio: 42 stations (Jazz)
player: playing stream http://...
```

`radio: bad JSON from <mirror>` once is a mirror hiccup; on every genre it means the
network path is broken. `stream: <error> (<url>)` is the stream-level failure —
record the exact text, it distinguishes DNS/TLS/HTTP/timeout problems.

**Pass:** at least one station per genre family plays; Audius and Archive lists load;
no UI freeze on a slow or failed request.

---

## 10. TLS specifically

**Steps**

1. Note the log line at startup: it should say `http: ready (verifying
   certificates)`.
2. Confirm date/time in Settings → Date & Time is correct (within a few minutes).
3. Play a radio station and load an Audius and an Archive list (all HTTPS).
4. Restart the app and repeat once, to check the behaviour is consistent.
5. If any request fails, look for the fallback line in the log.

**Expect**

- HTTPS works with verification enabled: this is the main TLS question, and it is
  the one thing a host test cannot answer for the console's CA bundle and clock.
- If verification fails, the app retries once without verification, logs it, and
  shows the note `TLS verification failed; requests are running unverified.`
  Treat that as a **bug report item**, not a pass — online music works but the
  promise "verifying certificates" is not being kept on that console.
- After the fallback fires, the app does not repeatedly retry certificates for every
  request (one transition per session).

**Log**

```
http: ready (verifying certificates)
http: verification failed for https://..., retrying without verification
```

Record both lines verbatim, plus the console firmware version, if the second appears.
`certificate` must be in the first failure message for the retry to trigger at all; any
other TLS error surfaces as a stream/list error instead.

**Pass:** HTTPS radio, Audius and Archive all work, and the log still says
verifying certificates.

---

## 11. Network loss and recovery

**Steps**

1. Start a radio stream, then turn Wi-Fi off (Settings → Network → Wi-Fi off, or the
   quick menu).
2. Try to open a new genre, Audius and Archive with Wi-Fi off.
3. Turn Wi-Fi back on and retry the same actions.

**Expect**

- Playback stops with a clear error message within a few seconds; the app does not
  freeze, crash, or spin the spinner forever.
- Offline lists show an error/empty state, not a permanent "Loading".
- Local playback still works while offline, and Home/Library/Settings remain fully
  usable.
- After Wi-Fi returns, retrying loads lists without restarting the app.

**Log**

```
stream: <error> (<url>)
online: <error>
```

One or two lines per attempt is expected. A hang with no log line at all points at a
blocked worker — record how long the UI waited.

**Pass:** offline is handled gracefully, recovery works without a restart.

---

## 12. Quit and state persistence

**Steps**

1. Start a track, let it play 30 s, then Circle → Quit → Cross.
2. Watch the screen until the app is gone.
3. Relaunch and check Home resume, volume, repeat/shuffle and last tab.
4. Repeat, but this time quit from Now Playing (Triangle, then Circle to close, then
   Circle on Home).
5. Repeat once more while a stream is loading.

**Expect**

- The quit dialog appears immediately; there is no long freeze before the app
  closes.
- The console returns to the LiveArea, not to a black screen or a crash dialog.
- On relaunch: the resume card points at the track and position from step 1, volume
  and repeat/shuffle are unchanged, and the last tab is restored.
- Quitting during a loading stream does not hang and does not corrupt `state.json`
  (checked by the `store loaded:` line on next launch having sensible counts).
- A second launch does not show album-artifacts or leftover toasts.

**Log — the end of the session must look like this**

```
VitaWave shutting down
```

- The line appears **after** the last `player:` line, which shows the save-then-stop
  order was followed.
- `store: could not write <path>` means state was not saved — that is a data-loss
  bug, record it.
- A missing `VitaWave shutting down` line means the process was killed rather than
  shut down cleanly; note whether you used the PS button to close it instead.

**Pass:** clean exit, and everything is restored on the next launch.

---

## 13. Long run and performance

**Steps**

1. Play local music continuously for 30 minutes with the screen on.
2. Scroll Library and open/close Now Playing repeatedly during playback.
3. Try standby: press the PS button, wait 2 minutes, resume the app.
4. If convenient, leave it running for a couple of hours.

**Expect**

- Audio stays in sync after 30 minutes; no drift between the timer and what you hear.
- No progressive slowdown in scrolling or tab switching (a leak of textures or
  responses would show up here).
- Artwork does not disappear after browsing many albums (cache is capped at 12
  covers; old ones are re-fetched, not shown as black boxes).
- Standby/resume: either playback continues or it stops cleanly; a hard crash here
  is a finding.
- Temperature and battery drain are reasonable for a music player.

**Log:** look for repeated identical error lines or a growing pattern of
`stream:` / `http:` failures; neither should accumulate when idle.

**Pass:** no drift, no slowdown, no crash over the run.

---

## 14. Report template

Copy this into your notes for each failing item:

```
Console:        PCH-1000 / PCH-2000     Firmware: ______     CFW: ______
VitaWave.vpk:   size ________ bytes, built ________
Wi-Fi:          SSID ______, signal ____
Section/step:   e.g. §6 step 2 — seek to end
What I did:     ...
What happened:  ...
What I expected:...
Log excerpt (10-20 lines around the event, include the [ms] stamps):
...
Reproducible:   always / sometimes (__ of __ tries)
Files involved: exact filenames, formats, sizes
```

The three things most worth reporting even if everything "works": any
`http: verification failed` line, any file that plays with wrong pitch or speed, and
any seek where the timer and the audio disagree. Those indicate problems that are
invisible in the host tests.

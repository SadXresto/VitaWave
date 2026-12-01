# Changelog

All notable changes to VitaWave are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] - 2026-12-01

First release. The player is feature-complete and builds into an installable
VPK; see `DEVICE-TEST.md` for what still needs a run on real hardware.

### Added

* Whole-console library scan (`ux0:`, `uma0:`, `imc0:`, `xmc0:`) with system
  folders skipped and duplicate files de-duplicated.
* Decoders for MP3/MP2, FLAC, WAV (PCM 8/16/24/32-bit and float), Ogg Vorbis and
  AIFF/AIFC.
* Songs, albums and artists views, search, favourites and custom playlists.
* Internet radio and independent-stream playback over HTTPS with a bundled CA
  store.
* Black/electric-blue interface laid out for the Vita's 960×544 OLED panel.
* Host-side test suite (`make hosttests`) covering parsing, storage and buffering.
* GitHub Actions workflows that test every push and build the release VPK, with
  a published `VitaWave.vpk.sha256` checksum.

### Known limitations

* Not yet run on physical Vita hardware: audio output, decoding timing and
  networking are implemented and compile, but are untested on a console.
* No video, no streaming-service integration, no scrobbling.

[1.0.0]: https://github.com/SadXresto/VitaWave/releases/tag/v1.0.0

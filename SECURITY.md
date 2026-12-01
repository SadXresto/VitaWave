# Security policy

VitaWave runs entirely on the console: it scans local storage, plays local files
and talks to a handful of radio/stream endpoints over HTTPS. It has no accounts,
no telemetry and no server of its own.

## Supported versions

| Version | Supported |
| ------- | --------- |
| 1.0.x   | Yes       |

Fixes are shipped as new tags; older builds are not patched.

## Reporting a vulnerability

Please **do not** open a public issue for a security problem.

Use GitHub's private reporting flow instead:

1. Open the **Security** tab of this repository.
2. Choose **Report a vulnerability**.
3. Describe the issue, the build (`VitaWave.vpk` checksum or tag) and how to
   reproduce it.

You can expect an acknowledgement within a few days. Once a fix is ready the
report is disclosed together with the release notes, and you are credited unless
you ask otherwise.

## Scope

Useful reports include memory-safety bugs in the parsers (MP3, FLAC, WAV, AIFF,
Ogg Vorbis), HTTPS/TLS handling for the streaming endpoints, and anything that
lets a malformed media file escape the player. Problems that require a modified
console, a custom firmware plugin or physical access to the memory card are out
of scope.

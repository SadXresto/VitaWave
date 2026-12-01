# Contributing to VitaWave

Thanks for taking a look. VitaWave is a small C application built with VitaSDK;
the whole player is a handful of modules under `src/`.

## Building

You need [VitaSDK](https://vitasdk.org) and Python 3 (the packaging scripts are
Python).

```sh
export VITASDK=/path/to/vitasdk
export PATH=$VITASDK/bin:$PATH
make            # builds VitaWave.vpk and validates the package layout
```

The build links against the curl that VitaSDK ships. If your toolchain built curl
against OpenSSL instead of mbedTLS, override the libraries:

```sh
make TLS_LIBS="-lssl -lcrypto"
```

## Tests

The parsers, playlist handling and buffering logic are covered by host-side
tests that do not need a console:

```sh
make hosttests
```

Please keep them green. If you add parsing or storage behaviour, add a check to
the suite in the same pull request.

## Pull requests

* One topic per pull request, with a sentence explaining *why* the change is
  needed.
* Run `make` and `make hosttests` before opening it — CI runs both, plus a full
  VitaSDK build in the `vitasdk/vitasdk` container.
* User-visible changes belong in `CHANGELOG.md`.
* Nothing here has been run on physical Vita hardware. If you can test on a
  console, say so in the pull request — that is genuinely useful information.

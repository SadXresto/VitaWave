# Building VitaWave on Windows

VitaSDK is a GCC cross toolchain; on Windows it runs inside **MSYS2**, which
provides the POSIX shell and the `make` used by this project. Everything below
is done in an MSYS2 terminal, not in `cmd.exe`.

There are two routes. Route A (the official installer) is the fastest. Route B
builds the toolchain from source if you prefer.

---

## Route A — prebuilt VitaSDK (recommended)

### 1. Install MSYS2

Download and install [MSYS2](https://www.msys2.org/) with the default options,
then open **MSYS2 UCRT64** (or **MINGW64**) from the Start menu.

Install the build essentials:

```sh
pacman -Syu
pacman -S --needed make git tar xz unzip pkgconf
```

### 2. Install VitaSDK

Download the Windows installer from <https://vitasdk.org> and run it. It creates
a folder such as `C:\Users\<you>\vitasdk` containing `bin`, `arm-vita-eabi`, and
the environment script `environment.bat` / `environment.sh`.

In MSYS2, export the paths (adjust the location to yours):

```sh
export VITASDK=/c/Users/$USER/vitasdk
export PATH=$VITASDK/bin:$PATH
```

Check it:

```sh
arm-vita-eabi-gcc --version
vita-elf-create --help
vita-pack-vpk --help
```

### 3. Install the extra libraries

VitaSDK ships a package manager called `vdpm`. Run it non-interactively so it
does not stop for confirmations:

```sh
export VDPM_NONINTERACTIVE=1
vdpm libvita2d mpg123 flac libogg libvorbis curl zlib libpng libjpeg-turbo freetype
```

> `vdpm` needs network access and writes into `$VITASDK/arm-vita-eabi`. If it
> says a package is already installed, that is fine — it is idempotent.

The `curl` package from `vdpm` is built against **mbedTLS**; that is the one
VitaWave expects (the Makefile links `-lcurl -lmbedtls -lmbedx509 -lmbedcrypto`).

### 4. Build

```sh
cd /c/Users/$USER/Documents/VitaWave
export VITASDK=/c/Users/$USER/vitasdk
export PATH=$VITASDK/bin:$PATH
make
```

You should end up with `VitaWave.vpk` in the project folder. `make clean`
removes the object files; `make size` prints section sizes.

### 5. Run the unit tests (optional, no VitaSDK needed)

The host tests only need a native compiler. Inside MSYS2:

```sh
cd tests
make            # builds and runs vw_hosttests
```

---

## Route B — build VitaSDK from source

```sh
pacman -S --needed base-devel git cmake python3 wget unzip
git clone https://github.com/vitasdk/vdpm
cd vdpm
export VITASDK=/c/vitasdk
export PATH=$VITASDK/bin:$PATH
export VDPM_NONINTERACTIVE=1
./bootstrap-vitasdk.sh
./install-all.sh
```

This takes a while. Afterwards, install the libraries from Route A step 3.

---

## Environment variables

Every new MSYS2 window starts clean, so either export the variables again or put
them in `~/.bashrc`:

```sh
echo 'export VITASDK=/c/Users/$USER/vitasdk' >> ~/.bashrc
echo 'export PATH=$VITASDK/bin:$PATH' >> ~/.bashrc
```

If you prefer `cmd.exe` or PowerShell, use the `environment.bat` that ships with
the installer, then run `make` from the MSYS2 `bash` — `make` is not part of a
plain Windows install.

---

## Common Windows problems

| Symptom | Fix |
| --- | --- |
| `VITASDK is not set` | Export `VITASDK` in the same MSYS2 shell you run `make` from. |
| `arm-vita-eabi-gcc: command not found` | `$VITASDK/bin` is missing from `PATH`. |
| `cannot find -lvita2d` / `-lmpg123` / `-lcurl` | The `vdpm` step in Route A step 3 did not complete. Re-run it and check it exits with status 0. |
| `vita-pack-vpk: command not found` | Same as above: the `bin` folder is not on `PATH`. |
| `make: command not found` | You are in `cmd.exe`. Use the MSYS2 terminal. |
| Paths with spaces or `C:\` style | Always use MSYS2 paths (`/c/Users/...`), not `C:\Users\...`. |
| Build stops at `crtn.o: missing .note.GNU-stack` | This is a harmless linker warning from the toolchain, not an error. |

## Alternative: WSL

If you already use WSL2 (Ubuntu), the Linux instructions in
[README.md](README.md) work unchanged. Build inside WSL, then copy
`VitaWave.vpk` to Windows with `cp` to `/mnt/c/...` and transfer it to the Vita
with VitaShell over USB or FTP.

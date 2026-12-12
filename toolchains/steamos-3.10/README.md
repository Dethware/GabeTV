# steamos-3.10

Toolchain matching gabecube's SteamOS 3.10.1 (build 20261116.100, Preview channel): glibc
2.44, GCC 16.2.1, Qt 6.12.0 (base, declarative, multimedia with the ffmpeg backend, quick3d,
shadertools, tools; webengine is still 6.11.3), SDL3 3.4.18, FFmpeg 9.0, CMake 4.4, Ninja.

SteamOS itself can't build anything: no compiler, no CMake, and `/usr/include` is stripped.

## How it's made

The same way as [`steamos-3.9`](../steamos-3.9/README.md), with the 3.10 repositories:

- Base: `archlinux:base`, pinned by digest (only used for its pacman; every package is then
  replaced by SteamOS's version).
- `pacman.conf`: the SteamOS 3.10 repositories, as in gabecube's `/etc/pacman.conf`
  (`jupiter-3.10`, `holo-3.10`, `core-3.10`, `extra-3.10`, from
  `steamdeck-packages.steamos.cloud/archlinux-mirror`). gabecube also lists
  `multilib-3.10`; nothing we build is 32-bit.
- `keyrings/`: Valve's public package-signing keys (`holo.gpg`, `holo-trusted`,
  `holo-revoked`), copied from gabecube's `/usr/share/pacman/keyrings/` (package
  `holo-keyring 20250801-3`, the same keys as 3.9's).
- `pacman -Syuu` moves the base to SteamOS versions, then the toolchain is installed.
  The full package list is in the image at `/etc/toolchain-packages.txt`.

Build:

    docker build -t tv/toolchains/steamos-3.10:dev toolchains/steamos-3.10

## Verifying

`./verify.sh` compares every package present both in the image and on gabecube; all
versions must match.

## Preserving

Valve's 3.10 repositories keep receiving updates, so rebuilding later gives a newer
toolchain. The built image is kept in `../archive/steamos-3.10.tar.zst` (the latest row below).

| Built | Image ID | Verified |
|-------|----------|----------|
| 2026-11-30 | `sha256:391d0f29eacda8814aa617a3bb0865da3c3692c40a2b0228df752967c9961eb8` | `verify.sh`: 360 shared packages, all versions equal to gabecube (3.10.1, 20261116.100). |
| 2026-12-12 | `sha256:f9940985b3e734c7aa2fe43bb86f0e73104b91866cb8024f97f481561b42215d` | The same, plus `qt6-websockets` 6.12.0-1 in a layer of its own (for `tvlink/`). `verify.sh`: 361 shared packages, all versions equal to gabecube (3.10.1, 20261116.100). This is the archived one. |

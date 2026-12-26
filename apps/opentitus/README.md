# OpenTitus for the Steam Machine

[OpenTitus](https://github.com/peterix/OpenTitus), a modern engine for the DOS versions of
*Titus the Fox: To Marrakech and Back* and *Lagaf': Les Aventures de Moktar*, packaged as a
managed app for GabeTV. Both games live under one **OpenTitus** tile on Home (using its
built-in game picker when both are installed).

## Build and install

    ./build.sh     # builds build/opentitus/ (needs Zig 0.16.0)
    ./deploy.sh    # copies binary, manifest, icon and game data to ~/apps/opentitus on gabecube

`./build.sh` fetches the pinned release tag from GitHub (or set `SRC=/path/to/OpenTitus` to
build from a local checkout, or `VERSION=<tag>` for another release). It targets glibc 2.27
with SDL3 and miniaudio linked in, so no toolchain container is needed.

The original game files are proprietary and are not in this repository. `./deploy.sh` copies
`TITUS/` and `MOKTAR/` (including optional `AMIGA/` music and sound folders) from `DATA_DIR`
(default `~/bin/OpenTitus`) when present, and leaves your settings and saves on the Steam
Machine untouched.

## Run

Open it from the **OpenTitus** tile on Home (started as `opentitus.service`).

- **Leaving** (Home, the power menu, screensaver, screen off, sleep or Steam's menu) freezes
  the game in place so music and gameplay stop immediately; opening the tile again continues
  at the exact frame.
- **Closing** (hold OK on the tile → Close, or Quit from the game's menu) stops the game
  cleanly: OpenTitus saves its exact gameplay state so **CONTINUE** picks up where you left
  off.
- Hold OK on the tile → **Force close** kills it immediately.

Settings and saves live in `~/apps/opentitus/` on the Steam Machine (`settings.json`,
`titus.json`, `moktar.json`, `states/`).

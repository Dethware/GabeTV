# GabeTV: development

How the parts of this project fit together, the decisions they rest on, and what is planned.
What it is for users: [README.md](README.md). Each part has its own `DEVELOPMENT.md` for how
it works inside. Findings, measurements and rejected alternatives, with their dates, are in
the log: [docs/gabecube-findings.md](docs/gabecube-findings.md).

## The parts

The Steam Machine (`gabecube`) runs stock SteamOS in Gaming Mode: Steam's session, drawn by
gamescope. Everything of ours runs inside or next to that session.

| Part | What it is | Runs as | Its notes |
|---|---|---|---|
| `shell/` | The TV's home screen: places with apps, games, photos and the weather, the screensaver, idle and power | An X11 window in the Gaming Mode session, a user service | [shell/DEVELOPMENT.md](shell/DEVELOPMENT.md) |
| `controllers/` | The only program that talks to the Joy-Cons and the Pro Controller | A system service running as the user | [controllers/DEVELOPMENT.md](controllers/DEVELOPMENT.md) |
| `tvlink/` | The only program that talks to the TV over its own network cable: power, picture off and on, volume, inputs, buttons, settings | A user service; the cable itself is systemd-networkd's | [tvlink/DEVELOPMENT.md](tvlink/DEVELOPMENT.md) |
| `assistant/` | The voice assistant: speech recognition for the remote's Assistant button and GLaDOS's voice, all on the machine | A user service | [assistant/DEVELOPMENT.md](assistant/DEVELOPMENT.md) |
| `apps/webapp/` | A website as a program of its own; YouTube is its first site | A user service per site the shell starts and shows | [apps/webapp/DEVELOPMENT.md](apps/webapp/DEVELOPMENT.md) |
| `apps/visualizer/` | A music visualizer: Milkdrop presets drawn by libprojectM to what the machine plays, the good ones marked by the viewer | A user service the shell starts and shows | [apps/visualizer/DEVELOPMENT.md](apps/visualizer/DEVELOPMENT.md) |
| `apps/music/` | The music player: the library on Navidrome, played with libmpv, playing on when it is left | A user service the shell starts and shows | [apps/music/DEVELOPMENT.md](apps/music/DEVELOPMENT.md) |
| `apps/jellyfin-desktop/` | Jellyfin's player, patched to behave on a TV | A user service the shell starts and shows | [apps/jellyfin-desktop/README.md](apps/jellyfin-desktop/README.md) |
| `apps/eden/` | The Eden emulator with our controller source and patches | A user service the shell starts and shows | [apps/eden/DEVELOPMENT.md](apps/eden/DEVELOPMENT.md) |
| `apps/opentitus/` | OpenTitus (*Titus the Fox* and *Moktar*), built with Zig | A user service the shell starts and shows | [apps/opentitus/README.md](apps/opentitus/README.md) |
| `system/` | The remote's key map and pairing script, a watchdog for Steam's interface | Files in `/etc`, a user service | [system/steam-ui-watchdog/README.md](system/steam-ui-watchdog/README.md) |
| `shared/` | Code the shell and its own programs build in (the controller as keys, being shown by the shell) | Linked into each | [shared/DEVELOPMENT.md](shared/DEVELOPMENT.md) |
| `toolchains/` | Container images with SteamOS's own package versions, to build all of the above | On the development machine | [toolchains/README.md](toolchains/README.md) |

How they meet:

- **The screen.** The shell tags its window as a "game" for gamescope and puts itself first
  in gamescope's list of what to show; Steam keeps running behind it for games, downloads
  and its own menus. A program the shell starts itself (YouTube, Jellyfin, Eden, the
  visualizer) is tagged the same way and shown in place of the shell; Home brings the shell
  back. What such a program plays reaches the shell over MPRIS, which is also how the shell
  pauses it.
- **Input.** The remote's keys and Steam's virtual gamepads reach the shell. The Joy-Cons
  and the Pro Controller reach nothing directly: the controller service owns them and makes
  virtual controllers for Steam and ordinary programs, and gives an emulator of the Switch
  each physical controller by itself over a socket.
- **Games.** Steam games start through Steam and take the screen from the shell; Switch
  games run in Eden as one of the shell's own programs.

## Constraints

- **Stock SteamOS.** It gets new hardware support first (HDMI 2.1, drivers). Its root is
  read-only with A/B updates, so everything of ours lives in `/home`, in user systemd units,
  or in `/etc` with an entry in the update keep-list. Living inside Steam's session has a
  price: Steam's menu hangs when it is opened while a window Steam didn't start is one of
  gamescope's apps, which the shell's window always is, and making the shell a game Steam
  runs instead takes the screen out of the shell's hands
  ([log](docs/gabecube-findings.md), "Steam unstable"). The hang is a focus fight between
  the two popup windows of Steam's menu, which leaves the interface's page behind on style
  recalculations ([log](docs/gabecube-findings.md), "Steam's menu hang, captured"). The
  watchdog (`system/steam-ui-watchdog`) breaks the fight within milliseconds by hiding the
  menu popup for 0.1 s, from outside, through X's RECORD extension. A hang that gets
  through anyway is ended after 15 s; Steam may then stay slow until it is restarted. The
  same menu asks cecd to wake the TV each time it opens; opened quickly many times, the
  wakes overflow cecd's message channel and a bug in cecd drops its CEC device for good
  ([log](docs/gabecube-findings.md), "cecd's dropped device"). The watchdog restarts cecd
  when a `/dev/cecN` has no device on the bus. Both are reported to Valve; their state is in
  [#1](https://github.com/Dethware/GabeTV/issues/1) and
  [#2](https://github.com/Dethware/GabeTV/issues/2).
- **Programs are plain folders under `/home`**, built against the libraries SteamOS ships,
  with the few it lacks next to them. No Flatpak or similar.
- **SteamOS can't build anything** (no compiler, stripped headers): everything is built in
  the toolchain images and copied over, in the image of the SteamOS version the machine
  runs. A SteamOS update that changes library versions (FFmpeg, Boost) leaves programs
  built against the old ones without them until they are rebuilt in the new image.
- **Qt is SteamOS's own**, the version it ships (6.12.0 with SteamOS 3.10, Qt WebEngine
  still 6.11.3), relying on Qt's ABI compatibility. The shell is Qt/QML with a C++ backend,
  no web stack for its own interface.

## Decisions

1. **Our own window inside the stock Gaming Mode session**, not a session of our own and not
   a non-Steam shortcut. Steam stays in charge of games, Steam Input and its menus.
2. **"Places", not shelves.** The interface is a spatial library with stable positions that
   never reorder by themselves, and it unifies every source: Steam, emulators, media apps,
   photos. All of it is usable with a d-pad or a TV remote; no mouse or keyboard needed.
3. **The shell owns idle behaviour**: screensaver (photos), screen off, sleep. No Steam
   startup movies or Steam screensaver.
4. **The device you pick up suggests what you want to do.** Not a rule, but it guides the
   design: the remote is for the TV (its Home brings back the shell); the Steam Controller
   is for Steam games (its Steam buttons open Steam's own screens); Nintendo controllers are
   for Nintendo games; a Joy-Con in the Ring-Con is for Ring Fit Adventure. The shell may
   later react to which device wakes up or connects.
5. **We override everything about the Nintendo controllers.** One service of ours does what
   a Switch does with them: pairing, forming two into one, player lights, battery, the
   Ring-Con, Home. Nothing is built on Steam's Joy-Con support, `joycond`, SDL's Joy-Con
   driver or an emulator's own: each does it its own way, and glue between them breaks with
   a random update. An emulator may be patched to fit, and ours is.
6. **A parked game stays** until it is closed; the TV asks before another game is started
   next to one. Joy-Cons that come back (after sleep) need L+R again, as on a Switch.

## Hardware

- **Steam Machine**, hostname `gabecube`, reachable with `ssh deck@gabecube`. HDMI 2.1 with
  VRR. Above 4K60 it needs HDMI 2.1's FRL, which SteamOS drives from 3.10 on (Preview
  channel); 4K144 and 4K240 are announced for later ([log](docs/gabecube-findings.md),
  "Steam in a nested gamescope"). Its
  HDMI-CEC goes one way only: the machine turns the TV off and on with its screen
  (`shell/DEVELOPMENT.md`, Power), and the TV may not act on the machine (Steam's HDMI CEC
  settings: no remote control input, no sleep or resume with the TV). Wake-ups from CEC
  were spurious earlier.
- **Display.** An LG OLED G6 55" (`OLED55G64LW`) on HDMI, to be wall-mounted and kept
  offline, possibly with its radio module removed, which leaves an IR-only remote; it
  should boot to its last HDMI input. On an OLED nothing static may stay on screen for
  hours. With "HDMI Ultra HD Deep Colour" on for its input it announces up to 4K120, VRR
  40–120 Hz and HDR; HDR is still to be set up. VRR is not used: with it the whole picture
  flickers (one brighter frame now and then), in games' dark scenes and all over the shell
  and YouTube ([log](docs/gabecube-findings.md), "Steam in a nested gamescope"). It is just a screen: the LG remote is only
  for when the TV does something by itself.
- **Sound.** A Philips HTL3310 soundbar on the TV's ARC port; the machine's sound goes to
  the TV over HDMI. The TV's audio input setting must be PCM, not bitstream (its output
  can be auto): otherwise it tells the machine it takes no sound formats and the machine
  has no HDMI sound at all (log, "HDMI sound through the TV"). The soundbar doesn't report
  its volume to anyone, so no level is shown anywhere, not even by the TV. It goes quiet
  during silence and clicks when sound starts again, so `system/soundbar-keepalive` plays
  an inaudible tone (20 Hz, −50 dB) all the time. It has no firmware updates. An LG NS90
  is ordered to replace it, which should fit the TV better; with it, try without the
  keep-alive first. The machine's own volume stays at 100 %.
- **Volume.** The remote's volume and Mute buttons send LG's infrared codes to the TV
  (`system/remote-ir.py` loads them into the remote), and the TV passes them to the
  soundbar over CEC and shows + or − and mute. Those buttons don't reach the machine. The
  machine's own way, SteamOS's `cec-audio-control` sending volume steps over CEC, works
  for volume but leaves the TV showing nothing, and its mute never gets through PipeWire.
- **Input.** The Steam Controller; the Google TV remote, paired to the Steam Machine over
  Bluetooth for everything but volume and Mute, which go to the TV as infrared; two
  pairs of Joy-Cons, a Pro Controller and a Ring-Con with its leg strap. Keyboard and mouse
  are optional. A button on a paired Joy-Con or Pro Controller wakes the machine from
  sleep. The remote can wake it only if it let go of its connection by itself (about 30
  minutes after its last use) before the machine went to sleep; then merely moving it
  wakes the machine. So the shell sleeps only after the remote has let go, and keeps the
  screen off after a wake by the remote until a key is pressed (`shell/DEVELOPMENT.md`,
  Idle; log, "Two ways of going to sleep").
- The Steam Machine is the only source: no HDMI switch, no streaming dongle, no Switch.

## Apps

| Need | How | State |
|---|---|---|
| YouTube | The TV interface smart TVs use (`youtube.com/tv`), as a site of the web app program | In the shell |
| Jellyfin | Jellyfin Desktop in its TV layout, built from source with patches | In the shell |
| Photos | Built into the shell with the Immich API: albums, memories, viewer, screensaver. It uses a dedicated TV account that sees the albums shared with it and owns no photos | In the shell |
| Steam games | Steam's library, started through Steam | In the shell |
| Ring Fit Adventure, other Switch games | Eden, built from source, with the real Joy-Cons and Ring-Con through the controller service | Ring Fit plays; more games are next |
| Titus the Fox, Moktar | OpenTitus (`apps/opentitus`), built with Zig, frozen in place when hidden | From a tile on Home |
| Music | A player program of its own with its own screens (`apps/music`: libmpv, MPRIS), shown by the shell and playing on when it is left, streaming from Navidrome on mikoshi. The music project, a private repository beside GabeTV, will also move playback between the TV, the phones and the workstation, and takes the player's core from here when it needs it ([log](docs/gabecube-findings.md), "Music", "The music player, its own app") | Plays on the TV, with lyrics, from a tile on Home. The first version: its screens need a lot of work |
| Music visualizer | Our own program with libprojectM: every preset of the pack, the viewer marks the good ones and turns off the rest, and the good ones change when the song changes, not on a timer ([log](docs/gabecube-findings.md), "A music visualizer") | From a tile on Home. Where else it starts from (the screensaver while music plays, the power menu) is open |

Waydroid, if it comes to that: it needs binder in the kernel, and the install scripts for
SteamOS that exist modify the read-only root and break on updates. It is regular Android,
not Android TV, so the TV versions of apps may not appear or behave.

## Next

Larger pieces, roughly in order. Each part's own `DEVELOPMENT.md` has its smaller ones.

1. A pass over the controller service, the Eden source and the shell for refactoring and
   architecture. The shell discovers installed apps from their manifests (`app.json`) and
   icons (`shell/DEVELOPMENT.md`, Managed apps); next are shared helpers, bug fixes and
   tighter module contracts.
2. The Joy-Con's IR camera in Eden: the heart-rate plugin goes through every layer; the
   camera's other modes (a picture, moment, clustering, pointing) come later, each on its
   own where it makes sense.
3. More Switch games than Ring Fit, each with its own tile and its own unit for Eden in
   place of `eden.service` naming Ring Fit. The shell reads a game's name and icon from the
   game file itself, not through the emulator, which may be exchanged one day: Ring Fit's
   tile on Home shows its icon (`shell/DEVELOPMENT.md`, "A Switch game's icon"). Where more
   games go is open: not a group in the Games place for now ([log](docs/gabecube-findings.md),
   "One tile with its icon").
4. User profiles: a system of its own, to be built from the ground up. They apply to
   photos (each person's own Immich photos and memories), YouTube, Eden (its user and
   saves) and probably some of the settings.
5. The voice assistant ([assistant/DEVELOPMENT.md](assistant/DEVELOPMENT.md)) searches in
   YouTube and repeats everything else until there is an LLM
   ([log](docs/gabecube-findings.md), "Trimming voice commands"). Next: general text input,
   hearing over the TV's sound, telling people apart, and an LLM on mikoshi that answers.
6. Long term, a base of our own in place of stock SteamOS, with Steam as one program among
   others rather than the session everything lives in. Steam in a gamescope of its own,
   nested as one window, was tried by hand: no menu hangs, about 1 % slower, with a few
   settings it needs ([log](docs/gabecube-findings.md), "Steam in a nested gamescope").

## Known bugs

Known bugs are GitHub issues with the label `bug`:
https://github.com/Dethware/GabeTV/issues?q=label%3Abug. Those caused by Steam or SteamOS
also have the label `upstream` and link to where they are reported.

## Open questions

- How user profiles work.

## Ideas, not now

- Receiving from phones with an open protocol. Wanted: an FCast receiver
  (https://fcast.org/). Other candidates: YouTube's "link with TV code" and DIAL, AirPlay
  (UxPlay), DLNA/UPnP rendering, Spotify Connect (librespot). Google Cast needs device keys
  and is out.
- The machine in Home Assistant, starting small and growing: what is playing; the loaded
  apps and the running game, with a way to stop each; power (wake, sleep, power off); the
  controllers; the history of wake-ups and what caused them. Each part knows its own piece
  (the shell what plays and runs, the controller service the controllers, wake-log the
  wake-ups). Not decided:
  - The connection. Probably MQTT with Home Assistant's discovery, so the entities appear
    without anything installed in Home Assistant. That needs a broker, which Home
    Assistant doesn't have yet: it will be a Docker container of its own beside it.
  - Whether one bridge program gathers the parts' states over D-Bus, or each part connects
    by itself.
  - Asleep, the machine can't answer. It has to say so before it sleeps and again when it
    wakes, and someone has to wake it from outside. Wake-on-WLAN works from s2idle (magic
    packet to `wlan0`), with a workaround in the shell for the QCA2066 firmware's spurious
    `WOW_REASON_PAGE_FAULT` wakes
    ([SteamOS#3247](https://github.com/ValveSoftware/SteamOS/issues/3247);
    [log](docs/gabecube-findings.md), "Wake-on-WLAN and the immediate-wake race").
  - The sign-in for the broker stays on the machine, like the Immich key.
- The remote's battery in the shell: its level beside the controllers' and a warning when
  it runs low, before it goes silent. The remote reports it over Bluetooth's Battery
  Service, and UPower already lists it ([log](docs/gabecube-findings.md), "A second
  remote: Google TV Remote").
- The Ring-Con as a way to steer outside games: squeeze to confirm, pull to cancel, turn and
  point to move.
- Owning all input, so a game can keep running behind the shell (online games, a call app
  beside a game). Steam Input feeds the controllers to the running game whatever is on
  screen, which is why the shell freezes a game it is in front of
  ([log](docs/gabecube-findings.md), "The shell over a running Steam game: input"). Taking
  Steam's virtual pads for the shell while it is in front (`EVIOCGRAB`) is untested.

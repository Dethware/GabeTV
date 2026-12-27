# gabecube: findings

The project's log: what we've learned about the Steam Machine and the shell by probing and
using them, with dates. Entries are added, not rewritten; a later entry corrects an earlier
one. Everything here was observed on the machine unless marked *inferred*. How things work
now is in [shell/DEVELOPMENT.md](../shell/DEVELOPMENT.md); how to use them in
[shell/README.md](../shell/README.md).

## System (2026-11-21)

- SteamOS 3.9.5, build 20261023.100, `steamdeck_stable` Steam client branch.
- Kernel `7.2.7-valve2-2-neptune-72`. Board `Fremont` (Valve), 16 GB RAM.
- gamescope 3.16.30.1, Mesa 26.1.2, steamos-manager 26.4.1, SDDM 0.21.
- Output: `HDMI-A-1` to the old AMH monitor (EDID "A409U"), 60 Hz only, no HDR, no VRR.
- `deck` is in `wheel`, but sudo needs a password (none usable over SSH yet).

## How Gaming Mode starts

1. SDDM autologin: `/usr/lib/sddm/sddm.conf.d/holo.conf` sets `User=deck`,
   `Session=gamescope-wayland.desktop`, `Relogin=true`.
2. `gamescope-wayland.desktop` runs `start-gamescope-session`, which only does
   `systemctl --user --wait start gamescope-session.target`.
3. `gamescope-session.target` (in `/usr/lib/systemd/user/`):
   - `Requires/BindsTo=gamescope-session.service` → `/usr/lib/steamos/gamescope-session`:
     exports ~50 `STEAM_*`/`GAMESCOPE_*` feature flags, then
     `exec gamescope --xwayland-count 2 -e -R <socket> -T <stats> ...`.
     It writes the session environment to `$XDG_RUNTIME_DIR/gamescope-environment`.
   - `Upholds=steam-launcher.service` → `steam -steamos3 -steampal -steamdeck -gamepadui`
     (or `~/devkit-game/devkit-steam` if present).
   - `Wants=` mangoapp, ibus, steam-notif-daemon, galileo-mura-setup.
4. `steamos-manager` switches Game/Desktop mode by writing
   `zz-steamos-autologin.conf` / `zzt-steamos-temp-login.conf` into `/etc/sddm.conf.d/`
   (*inferred* from strings in the binary; the directory is empty now).
   `steamosctl get-default-login-mode` → `game`.

## What persists

- `/` is read-only btrfs (`steamos-readonly status` → enabled). `/usr/local` is read-only too.
- `/home`, `/var`, `/opt`, `/srv`, `/root`, `/nix`, `/var/lib/flatpak` are writable and persistent.
- `/etc` is an overlay (upper in `/var/lib/overlays/etc/upper`). An atomic update **drops all
  `/etc` changes** except the keep-list `/usr/lib/rauc/atomic-update-keep.conf`. Relevant kept paths:
  - `/etc/sddm.conf.d/*`
  - `/etc/systemd/system/*.service`, `*.service.d/**`, `*.wants/**`
  - `/etc/environment`
  - `/etc/atomic-update.conf.d/*.conf` (add our own keep entries here)
  - **Not kept:** `/etc/systemd/user/`.
- User unit search path puts `~/.config/systemd/user` before `/usr/lib/systemd/user`, so we can
  override or extend every Gaming Mode unit without root.
- logind has `KillUserProcesses=True`: processes started from SSH die when the SSH session ends.
  Start long-lived test processes with `systemd-run --user`.

## Custom session: options

- **User-unit drop-ins (no root):** extend or replace pieces of `gamescope-session.target`
  from `~/.config/systemd/user`. Autologin and the Desktop/Game switch keep working.
  Risk: a broken override makes the session restart-loop (SSH still works).
- **Own SDDM session (root):** both session dirs are read-only; a file in `/etc/sddm.conf.d/`
  could add a `/home` session dir, but would compete with steamos-manager's autologin files.

## gamescope focus control (tested 2026-11-21)

**Summary:** inside the stock session, with no changes to it, a program of ours can:
show itself by tagging its window `STEAM_GAME=<id>` and putting `<id>` first in
`GAMESCOPECTRL_BASELAYER_APPID`; launch games via `steam://rungameid/`; get the screen back
by re-claiming the base layer after Steam rewrites it on game launch/exit; and read the
controller from Steam's virtual Xbox pad. The Steam menu and QAM still work on top of it.

gamescope runs with `-e` (Steam integration) and reports
`Virtual connector strategy: SteamControlled`. Focus is decided by X properties on display `:0`.

| Step | Action | Result |
|---|---|---|
| 1 | Plain X11 window on `:0` | Mapped and resized to full screen, but **not focusable, not shown** |
| 2 | Set window property `STEAM_GAME=424242` (CARDINAL) | Listed in `GAMESCOPE_FOCUSABLE_APPS`, still not shown |
| 3 | Set root property `GAMESCOPECTRL_BASELAYER_APPID=424242,769` | **Shown immediately**; focus, input and keyboard focus on it |

- The first app ID in `GAMESCOPECTRL_BASELAYER_APPID` wins. 769 is Steam's own UI.
- Steam idle (screensaver): it did not rewrite the property during the 17 s we held it.
- Restoring the property to its previous value put Steam back on screen.
- Steam's normal value was `413091, 769`; 413091 is not identified yet.

### Game launch from our window (tested 2026-11-21)

Our window held the base layer (`424242, 769`), then we ran
`steam steam://rungameid/1233070` (Isles of Sea and Sky) from outside Steam, with the
environment from `gamescope-environment`. Focus log (0.5 s polling):

| Time | `BASELAYER_APPID` | Focused | Event |
|---|---|---|---|
| 14:47:19 | `424242, 769` | 424242 | our window on screen |
| 14:47:21 | | | `steam://rungameid/1233070` sent |
| 14:47:22 | `413091, 1233070, 769` | 769 | Steam **overwrote our value** at once |
| 14:47:28 | `413091, 1233070, 769` | 1233070 | game window up and on screen |
| 14:48:18 | | | game's scope stopped (`systemctl --user stop app-steam-app1233070-*.scope`) |
| 14:48:20 | `413091, 769` | 769 | Steam shows the game's library page; our window stays hidden |
| 14:48:55 | `424242, 769` | 424242 | we set it again: back on screen, held ≥ 15 s with Steam idle |

- The `steam://` URL works from outside Steam; the running client picks it up.
- Steam rewrites the base layer on launch and on exit, dropping our app ID both times.
  Our window stays focusable (`GAMESCOPE_FOCUSABLE_APPS` keeps 424242).
- So returning to our shell after a game means **watching the root properties and re-claiming**
  when the game's app ID disappears. Steam doesn't fight a re-claim while idle.
- The game ran on the second Xwayland (`:1`, `STEAM_MULTIPLE_XWAYLANDS=1`) in its own
  systemd scope `app-steam-app<id>-<pid>.scope`; stopping that scope is a clean way to kill a game.

### Steam button, Quick Access Menu, controller input (tested 2026-11-21)

Our window on the base layer; someone at the TV pressed controller buttons, the Steam button and the
**…** button (14:49–14:51).

- `GAMESCOPECTRL_BASELAYER_APPID` **did not change** during any of it: the Steam menu and
  the QAM are overlays above the base layer, not focus switches.
- Our window saw only X focus-out/focus-in pairs (8 of them) while the overlays were open.
  It got **no key or mouse events**: Steam Input doesn't map the controller to keyboard/mouse
  for an app ID it doesn't know.
- The Steam Controller's raw HID devices (`hidraw2-5`) are held by Steam. Its evdev nodes
  (`Steam Controller Puck`, event6/7/12/17) and Steam's virtual **"Microsoft X-Box 360 pad 0"**
  (`event19`, via uinput) are readable by `deck` through ACLs.
- Second round (14:51–14:52), evdev capture while our window had focus:
  - **Steam's virtual pad (`event19`) delivered everything**: buttons as `BTN_SOUTH/EAST/
    NORTH/WEST` (304/305/307/308), bumpers (310/311), Start (315); sticks on `ABS_X/Y/RX/RY`,
    triggers on `ABS_Z/RZ`, d-pad on `ABS_HAT0X/Y`. It also streams stick jitter at rest.
  - The controller's own evdev nodes (`Steam Controller Puck`) sent **nothing**: Steam has
    the hardware in its own mode.
  - The pad is recreated when the session restarts (it got `event19` again by chance), and
    has no `/dev/input/by-id` link: find it by name.
  - So our shell can read the controller as a standard gamepad (evdev or SDL) from `event19`,
    with Steam Input still active. *Inferred:* the same pad feeds games, so the shell must
    ignore input whenever `GAMESCOPE_FOCUSED_APP` isn't its own app ID.
  - Not checked: whether the pad keeps sending while the Steam menu/QAM is open, and whether
    `event19` stays the same device across Steam restarts.
- `cecd` exposes an evdev device (`cecd cros-ec-cec`, event13): TV remote keys over CEC may
  arrive as plain key events.

### Steam restart (tested 2026-11-21)

Our window held the base layer; then `systemctl --user restart steam-launcher.service`.

- Steam was back in ~3 s and **reset the base layer to `413091, 769`**, taking the screen.
  Our window stayed focusable.
- `gamescope-session.target` has `Upholds=steam-launcher.service`: stopping Steam is
  immediately followed by a start. To change Steam's files while it's down, act within ~2 s
  of the stop, or stop the whole session.
- Every Steam start (also each Gaming Mode restart) plays Steam's **startup movie**, loud,
  before Big Picture appears.
- Steam's own settings for this live in its config: `"CurrentScreensaver" "steam-bouncinglogo"`
  and a startup-movie list (`GetStartupMovies`).
- Re-claim rule that covers launch, exit and restart: claim the base layer whenever its list
  holds only Steam's own entries (`413091`, `769`), never while a game's app ID is in it.
- `413091` isn't an installed app; it appears only in another app's depot list in Steam's
  cache. Probably a Steam-internal placeholder (*inferred*).

### Our program as a non-Steam shortcut ("B-lite", tested 2026-11-21)

Added with `steam steam://addnonsteamgame/<url-encoded path>` (after `touch /tmp/addnonsteamgamefile`;
this is what `steamos-add-to-steam` does). Steam wrote `userdata/<id>/config/shortcuts.vdf` at once;
shortcut app ID 3564817749, launched with `steam://rungameid/<(appid << 32) | 0x02000000>`.

| Time | `BASELAYER_APPID` | Focused | Event |
|---|---|---|---|
| 15:12:22 | | | `steam://rungameid/15310775648188891136` (our shortcut) |
| 15:12:23 | `413091, 3564817749, 769` | 769 | Steam inserts the shortcut's app ID |
| 15:12:32 | `413091, 3564817749, 769` | 3564817749 | our window on screen (~9 s after launch) |
| 15:12:34 | | | `steam://rungameid/1233070` (real game) sent while ours runs |
| 15:12:39 | `413091, 1233070, 769` | 1233070 | game on top, no prompt |
| 15:12:49 | | | game's scope stopped |
| 15:12:52 | `413091, 3564817749, 769` | 3564817749 | **Steam put our window back by itself** |

- Steam started it via `reaper SteamLaunch AppId=3564817749 -- <exe>` in scope
  `app-steam-app3564817749-<pid>.scope`, on Xwayland `:1`, with `SteamGameId`, `SteamAppId`,
  `SteamOverlayGameId` set. gamescope derived the app ID itself; no `STEAM_GAME` property needed.
- **A Steam dialog popped up on screen** during the launch: several controller images and
  text about an "external controller"; it had to be confirmed with the controller.
  *Inferred:* a per-game controller prompt Steam shows for a game it has no controller info
  for (a new non-Steam shortcut has none). It's not in Steam's
  logs. It likely explains part of the ~9 s start. Unknown whether it comes back on every launch.
- Steam Input applied the gamepad template `controller_neptune_gamepad_fps.vdf`: no
  keyboard/mouse events in our window; reading the virtual pad would still work.
- So in B-lite, Steam handles returning to our shell after games; no property juggling.
- Things to weigh (*inferred*, not tested): Steam considers a game running all the time
  (Steam's "downloads during gameplay" setting, idle/suspend behavior, the Steam menu showing
  our shell as the running game); slow (~9 s) start; our shell lives inside Steam's library.
- Removing the shortcut: stop Steam and delete `shortcuts.vdf` (it didn't exist before);
  Steam keeps a playtime entry for the app ID in `localconfig.vdf`.

### Steam button, Quick Access and Home while the shell has the screen (tested 2026-11-21)

- Steam keeps the Steam and … buttons (they never reach SDL). Its main menu and Quick
  Access are drawn **in Steam's own window**, so with the shell on top they open unseen
  (only Steam's sounds play).
- The shell's window does **not** lose X focus when they open (a Tk test window did earlier).
- Steam button: Steam writes root `GAMESCOPE_BLUR_MODE` (value 0) each time its main menu
  opens; nothing when it closes. The shell uses that to step aside (works).
- Quick Access (…): **no X property change at all**, neither on the root nor on Steam's
  window (`STEAM_OVERLAY`, `STEAM_INPUT_FOCUS`, `STEAM_NOTIFICATION` unchanged). Only Steam's
  logs show it: `logs/webhelper.txt` `QuickAccess_uid2-'QuickAcces': WasHidden 0` (open) /
  `WasHidden 1` (closed); `logs/controller_ui.txt` `Guide button sent to JS` for the Steam
  button.
- Remote Home: a passive key grab on the root window (`xcb_grab_key`, keycode 180 =
  `XF86HomePage`) delivers it to the shell even while Steam has focus (works).
- Controller: **while Steam's own UI has focus, Steam doesn't feed its virtual pad** (no
  events at all reach SDL), so no controller gesture can reach the shell then. Buttons are
  seen only while the shell (or a game) has focus.
- Steam's Big Picture shortcut **Ctrl+2** toggles Quick Access (sent with XTest /
  `xdotool key ctrl+2` while Steam is focused; logged as `WasHidden 0`/`1`). Ctrl+1 is
  presumably the main menu (not tried).
- Handing the screen to Steam right after Quick Access opened: once Steam closed it again
  ~1 s later (focus change), twice it stayed open.
- Steam's UI is Chromium (CEF); Decky Loader hooks it via CEF remote debugging
  (`.cef-enable-remote-debugging`, not enabled here). Option for deeper integration.

### Native Wayland clients (tested 2026-11-21)

- gamescope's socket `gamescope-0` advertises `xdg_wm_base` v3 and `zwlr_layer_shell_v1` v4,
  although the session doesn't pass `--expose-wayland`. Full list: `wayland-info` with
  `WAYLAND_DISPLAY=gamescope-0`.
- A GTK3 window with `GDK_BACKEND=wayland` connects and maps without errors, but is
  **never focusable or shown**, even with `424242` first on the base layer. Tried giving it an
  app ID three ways, none worked:
  1. `SteamLaunch AppId=424242` in its own command line;
  2. the same on a parent process;
  3. running it in a systemd scope named `app-steam-app424242-tvprobe.scope`
     (gamescope logs "AppID %u derived from cgroup for pid %d", so it reads cgroups somewhere).
- An X11 window in a scope named the same way didn't get an app ID either; it has no
  `_NET_WM_PID`, which may matter. Setting `STEAM_GAME` is the only route that worked.
- **Consequence:** in the stock session our shell has to be an X11 client (e.g. Qt with
  `QT_QPA_PLATFORM=xcb`, Chromium/Electron on X11).

#### With `--expose-wayland` (tested 2026-11-21, then rolled back)

Added via a user drop-in, no root and nothing in `/usr` touched:
`~/.config/systemd/user/gamescope-session.service.d/*.conf` set `Environment=PATH=<dir>:...`,
where `<dir>/gamescope` is a wrapper running `/usr/bin/gamescope --expose-wayland "$@"`.
This works because `/usr/lib/steamos/gamescope-session` runs `gamescope` by name.
Restarting Gaming Mode = `systemctl --user stop gamescope-session.target` (run via
`systemd-run --user`); SDDM's `Relogin=true` starts it again in ~40 s, with Steam.

- Session came up normally with the flag: Steam UI, mangoapp, all units active.
- The GTK Wayland window is **still not** in `GAMESCOPE_FOCUSABLE_*` (those list X windows only).
- Wayland windows get **app ID 0**, also when run in an `app-steam-app424242-*` scope.
- `GAMESCOPECTRL_BASELAYER_APPID=0` → the Wayland window **is shown** (gamescope's focus
  window `0x2`, appID 0) and gets keyboard focus. `424242` doesn't select it.
- GTK draws client-side decorations (title bar) unless the window goes fullscreen.
- Caveats: app ID 0 isn't unique to us; any other app-ID-less Wayland window would compete.
  No known way yet to give a Wayland window a real app ID.
- gamescope also logs that it looks for scripts in `/etc/gamescope/scripts` and
  `~/.config/gamescope/scripts` (both absent); see "gamescope Lua scripts" below.

Useful commands (with `DISPLAY=:0`, `XDG_RUNTIME_DIR=/run/user/1000`, `GAMESCOPE_WAYLAND_DISPLAY=gamescope-0`):

```bash
xprop -root GAMESCOPE_FOCUSED_APP GAMESCOPECTRL_BASELAYER_APPID GAMESCOPE_FOCUSABLE_APPS
gamescopectl focus_info      # dumps focus state into the gamescope-session journal
gamescopectl screenshot /tmp/x.png
```

## gamescope Lua scripts and convars (checked 2026-11-21)

- gamescope runs `*.lua` from `/usr/share/gamescope/scripts`, `/etc/gamescope`, and
  `~/.config/gamescope/` (user dir, no root, persistent). README: `/usr/share/gamescope/scripts/README.md`;
  it calls the system experimental and liable to change between versions.
- What scripts can do:
  - Define **known displays** (`gamescope.config.known_displays.<name>`): HDR metadata,
    colorimetry, refresh-rate lists, mode generation, matched by EDID vendor/product.
    Valve ships these for handheld panels only; one for the LG G6 could go here if needed.
  - Set **convars** (`gamescope.convars.<name>.value`).
  - **One hook only:** `OnPostPaint` (every frame). No window, focus or input hooks, so
    scripts **can't** replace the base-layer approach.
- Convars can also be changed at runtime: `gamescopectl <convar> <value>`. Full list: `gamescopectl help`.

### Screen off without CEC (tested 2026-11-21)

`gamescopectl drm_sleep_external_screen 1` → `/sys/class/drm/card0-HDMI-A-1/dpms` went
`Off` and `enabled` → `disabled` (HDMI signal stops); `... 0` → back `On` within 3 s.
Steam kept focus throughout.

- This is a candidate for the idle policy (screensaver → dim → **signal off**), with no CEC.
  The shell uses it now (2026-11-21), and for the remote's Power.
- The shell takes the sleep key from logind with an inhibitor lock
  (`Inhibit("handle-suspend-key", …, "block")` over D-Bus, no root); logind still logs
  "Suspend key pressed short" but doesn't suspend.
- Root `GAMESCOPE_INPUT_COUNTER` increments on keyboard-type input through gamescope (seen
  for the remote's keys, including Power); a key press handled by a root grab bumps it too.
- Steam's own idle settings live in `~/.local/share/Steam/config/config.vdf`:
  `IdleBacklightDimACSeconds`, `IdleScreensaverACSeconds`, `IdleSuspendACSeconds` (also
  `…BatterySeconds` variants) and `CurrentScreensaver`. A value only appears once changed
  from Steam's default. Defaults seen: dimming off, screensaver after 5 min, sleep after
  60 min. Since 2026-11-21 all three AC values are `0` (off); the shell's idle chain replaces
  them. Steam's screensaver seemed to close open Steam menus (with sounds) when it started.
- Untested: what the LG G6 does on signal loss (standby after a timeout?), and how it
  wakes when the signal returns. Nothing wakes the output automatically: our shell would
  set it back to `0` on input.

## Switching off the Steam Controller (tested 2026-11-21)

- The controller connects through its USB puck, `28de:1305` ("Valve Software Steam Controller
  Puck"; SDL calls it the Nereid dongle, `1304` = Proteus dongle). It exposes four HID
  interfaces (`hidraw2`–`5`), all with a uaccess ACL for `deck`; Steam has them open too.
- SDL's driver for the new controller (`SDL_hidapi_steam_triton.c`, "Triton") uses the same
  feature-report messages as the classic Steam Controller. `ID_TURN_OFF_CONTROLLER = 0x9F` is
  defined there but unused.
- Sending `01 9F 04 6F 66 66 21` (report ID 1, type 0x9F, length 4, "off!"), padded to 64 bytes,
  with `HIDIOCSFEATURE` as `deck`: accepted on `hidraw2`, `EPIPE` on the other three (no
  controller in those slots). Steam's `logs/controller.txt` then showed the wireless link
  ending ("Disconnect (Spontaneous)"). No root, Steam kept running.

## Google TV remote over Bluetooth (tested 2026-11-21)

Remote: Chromecast with Google TV (2020) voice remote. Pairing mode: hold **Back + Home**
until the light pulses.

- Paired from SSH with `bluetoothctl --agent NoInputNoOutput` (`pair`, `trust`, `connect`).
  The first `pair` timed out after 20 s, the second succeeded. No root needed.
- Re-pairing after using the remote with the Chromecast again (2026-11-21, after a reboot):
  bluetoothd logged `Failed to add device FC:A8:9B:28:99:BE (1): Failed (0x03)` four times,
  and in pairing mode the remote's light only came on for a few seconds and went out.
  Pairing with the Chromecast itself was just as flaky. **Pulling the batteries and putting
  them back fixed it**: the remote paired right away and the shell found its voice service.
  So the remote's own state is the likely culprit, not gabecube (inferred).
  `system/pair-remote.sh` forgets the old pairing, waits for the advert and retries
  pair/trust/connect; written for this but not needed in the end (untested).
- Shows up as BLE HID "Chromecast Remote" (`18D1:9450`, hid-generic via uhid), one evdev
  device, plus Battery Service (battery level readable via `bluetoothctl info`).
- Stayed connected to gabecube for 5+ minutes after pairing; the dongle didn't take it back.
- udev doesn't classify it as a keyboard (`ID_INPUT_KEY` only, no `ID_INPUT_KEYBOARD`), so
  it gets **no `uaccess` tag**: `deck` can't read its evdev node; only root can.
- gamescope does pick it up (it opens devices via logind). Keys our X11 window received:

  | Button | X11 keysym (keycode) |
  |---|---|
  | Ring up/down/left/right | `Up` (111) `Down` (116) `Left` (113) `Right` (114) |
  | Back | `XF86Back` (166) |
  | Home | `XF86HomePage` (180) |
  | Mute | `XF86AudioMute` (121) |
  | Volume rocker (side) | `XF86AudioRaiseVolume` (123) / `XF86AudioLowerVolume` (122) |
  | Power | `XF86ScreenSaver` (160) |
  | **OK (centre)**, Assistant, YouTube, Netflix, Input (bottom right) | nothing |

- Raw codes, read with `sudo evtest` (pressed OK, YouTube, Netflix, Assistant, Input, Power):

  | Button | HID usage (`MSC_SCAN`) | evdev key (code) |
  |---|---|---|
  | OK | `c0041` | `KEY_SELECT` (353) |
  | YouTube | `c0077` | `KEY_CAMERA_ACCESS_DISABLE` (588) |
  | Netflix | `c0078` | `KEY_CAMERA_ACCESS_TOGGLE` (589) |
  | Input (*inferred*, HID "Media Select TV") | `c0089` | `KEY_TV` (377) |
  | Power | `c019e` | `KEY_SCREENLOCK` (152) |
  | Assistant | — | nothing over HID (*inferred:* voice uses Google's vendor GATT service) |

  The device also declares `KEY_PLAYPAUSE`, `KEY_SEARCH`, `KEY_KBDILLUMUP` (unused by this remote).
- **Confirmed:** codes above 247 can't become X11 keycodes (evdev + 8 ≤ 255), so gamescope
  can't deliver OK, YouTube, Netflix or Input to X11 clients (Steam's UI included).
- Power arriving over Bluetooth means the shell can react to it (e.g. screen off / sleep),
  besides whatever the remote's IR side does to the TV.
### Key remap (installed 2026-11-21)

Files in this repo under `system/etc/`, installed with root to the same paths:
- `udev/hwdb.d/90-chromecast-remote.hwdb`: OK → `enter`, YouTube → `prog1`, Netflix → `prog2`,
  Input → `prog3`, Power → `sleep`.
- `atomic-update.conf.d/tv-remote.conf`: keeps the `.hwdb` file across SteamOS updates.

Install (as root): copy both, then `systemd-hwdb update` (writes `/etc/udev/hwdb.bin`, which
shadows `/usr/lib/udev/hwdb.bin`) and `udevadm trigger --action=change --subsystem-match=input`.
The trigger put the `KEYBOARD_KEY_*` properties on the device, but the keys only changed
**after the remote reconnected** (here: a suspend/resume cycle).

After an OS update, `/etc/udev/hwdb.bin` is dropped (not on the keep-list) and the `.hwdb`
stays. `systemd-hwdb-update.service` (`ConditionNeedsUpdate=/etc`, runs when
`/etc/udev/hwdb.d/` isn't empty) should rebuild it at boot. **Unverified until the next update**;
if it doesn't, the remap is just missing until `systemd-hwdb update` runs again.

Result in our X11 window:

| Button | Now arrives as |
|---|---|
| OK | `Return` (36) |
| YouTube / Netflix / Input | `XF86Launch1` (156) / `XF86Launch2` (157) / `XF86Launch3` (210) |
| Power | logind: "Suspend key pressed" → **suspends the Steam Machine at once** (`HandleSuspendKey=suspend`, remote is tagged `power-switch`) |

- Input confirmed as `c0089` (it produced `XF86Launch3`). Assistant sends no key (see below).
- Games can use it too: Isles of Sea and Sky was playable with the remote (keyboard input).
- Suspend test: Power at 15:46:26 → s2idle. **Pressing the remote didn't wake it**; the
  Steam Controller's Steam button did (15:46:41). bluetoothd logged
  "Controller resume with wake event 0x0" (not a Bluetooth wake). The remote reconnected
  18 s after resume, on its next button press. Our window got one `XF86WakeUp` on resume.
- Wake path looks allowed: the BT adapter is Valve's USB module `28de:1401` (btusb) on the
  same xHCI (`0000:07:00.3`) as the Steam Controller puck, both with `power/wakeup=enabled`;
  bluez reports `WakeAllowed: yes` for the remote; Valve set `ScanIntervalSuspend=2240`,
  `ScanWindowSuspend=224` in `/etc/bluetooth/main.conf`. Why the remote doesn't wake it
  is unknown.
- `btmon` trace across a suspend (2026-11-21 15:56–15:57; adapter reports as Qualcomm):
  - Suspend: kernel disconnects the remote ("terminated by local host for suspend"), sets
    LE passive scan, filter policy "ignore not in accept list", 1M PHY 1400 ms interval /
    140 ms window (+ Coded PHY 4200/420 ms), scan enabled; MGMT "Controller Suspended:
    page scanning and/or passive scanning". So wake-on-LE *is* configured.
  - 10 ms later the remote advertises (`ADV_IND`, connectable, appearance Keyboard,
    LE Limited Discoverable) and the controller reports it (still during suspend entry).
  - Then **no events for 40 s** while OK was pressed repeatedly on the remote; resume came
    from the Steam Controller ("wake event 0x0"); the remote reconnected 10 s after resume.
  - Running `btmon` from an SSH session dies with the suspend; start it with `systemd-run`.
- Second trace (16:01–16:02) with `ScanWindowSuspend=2240` (= interval, continuous scan;
  temporary edit of Valve's `/etc/bluetooth/main.conf`, reverted afterwards):
  - Remote is on the controller's accept list (`LE Add Device To Accept List` at startup).
  - Suspend scan: window = interval 1400 ms, accept-list filter, **`Filter duplicates: Enabled`**.
  - The remote's `ADV_IND` is reported 3 ms after the suspend scan starts, then **nothing for
    50 s** of button presses; still no wake.
  - On resume (Steam Controller) the kernel re-enables scanning and the remote's advert is
    reported **at once**, connection 47 ms later: it had been advertising during suspend.
  - **Conclusion (*inferred*, fits both traces):** the controller's duplicate filter already
    saw the remote in that first report, so later adverts are dropped as duplicates and never
    reach the host to wake it. The kernel sets that filter; no bluez setting changes it.
    Not the scan duty cycle.
- Wake with the remote is therefore not possible on stock SteamOS as is. Options: USB IR
  receiver learning the remote's IR power code; CEC; a kernel fix (report upstream/to Valve).
- For the shell to decide what Power does (screen off vs. suspend), it can hold a logind
  `handle-suspend-key` inhibitor lock; logind then leaves the key to us.

Alternative not used: a udev rule adding `uaccess` so our shell reads the remote's evdev directly.

### GATT services and the Assistant button (tested 2026-11-21)

Services (via bluez D-Bus `GetManagedObjects`, readable as `deck`):
standard GAP/GATT/Device Info/Battery (`180f`)/Scan Parameters (`1813`)/HID (`1812`), plus
- `ab5e0001-5a21-4f05-bc7d-af01f617b664`: **Android TV Voice** ("ATVV"). Chars: `ab5e0002`
  TX (write), `ab5e0003` audio (notify), `ab5e0004` control (notify).
- `f000bbc0-0451-4000-b000-000000000000`: TI OAD (*inferred:* firmware update).
- `d343bfc0-5a21-4f05-bc7d-af01f617b664`, `6c6f6701-5a21-…`: Google vendor
  (*inferred:* settings, maybe the IR code setup).

Subscribed (`StartNotify` over D-Bus as `deck`, **no root**) to ATVV control + audio while
pressing Assistant 4×, without any voice handshake:

- Press → control `04 03 02 <n>` (`n` counts up: `23`, `24`, `25`, `26`), then audio packets
  (160 bytes each, ~40/s) for as long as the button is held.
- Release → control `00 02`, audio stops.
- *Inferred from the Android TV voice protocol:* `04` = audio start, `00` = audio stop; the
  audio is the remote's microphone (likely ADPCM).
- That behaviour (hold-to-talk) was the remote's state left over from the dongle. After the
  remote reconnected a few times it sent **nothing** for Assistant until the host sent a
  capabilities request; the host has to pick the interaction model.

#### Voice protocol details (2026-11-21, evening)

Reference: Google's Android TV reference remote firmware in AOSP,
`platform/hardware/telink/atv/refDesignRcu` @ `47d234ba…`, `application/audio/gl_audio.{c,h}`.
The Chromecast remote runs different firmware (its replies differ in layout) but the
commands below work with it.

- Host → remote on `ab5e0002` (write without response):
  - GET_CAPS `0A <ver hi> <ver lo> <codecs hi> <codecs lo> <model>`. Version `01 00` selects
    protocol 1.0. **Model is a plain value**: `00` on request, `01` press-to-talk, `03`
    hold-to-talk; any other value (e.g. `07`, `04`, `02`) makes the remote ignore the button.
  - MIC_OPEN `0C <mode>` (2 bytes; on-request model), MIC_CLOSE `0D <stream id>`,
    MIC_EXTEND `0E <stream id>`.
- Remote → host on `ab5e0004` (notify): CAPS_RESP `0B …`, AUDIO_START `04 <reason> <codec>
  <stream>`, AUDIO_STOP `00 <reason>`, START_SEARCH `08`, SYNC `0A …`, MIC_OPEN_ERROR `0C <code>`.
- The Chromecast remote's CAPS_RESP for `0a 01 00 00 03 03`: `0b 01 00 02 03 00 a0 01 00 1a`
  = version 1.0, codec `02` (ADPCM 16 kHz), model `03` (confirms the request; it stayed `00`
  for invalid values), frame size `00 a0` (160), then `01 00 1a` (unknown).
- Hold-to-talk: press → `04 03 02 <stream>` + audio, release → `00 02`. No host replies.
  On request: press → `08`; the host must send MIC_OPEN; the stream ends with MIC_CLOSE or a
  15 s timeout (`00 08`).
- Audio (reference firmware): IMA ADPCM, 240 samples per packet (15 ms at 16 kHz), sent as
  raw chunks of the frame size; predictor/step index travel only in SYNC messages on the
  control characteristic.
- Audio (Chromecast remote, captured and decoded 2026-11-21): **160-byte notifications of raw
  IMA ADPCM, no header**, ~50/s = 16 kHz mono; **high nibble first**. No SYNC messages were
  sent, so each press decodes as one stream from predictor 0 / step index 0. (Low nibble first
  drifts away; a smoothness metric favoured the wrong order, the waveform picture didn't.)
  Microphone level is low: speech peaks ~7% of full scale. Sounds clear when amplified.
- The shell (2026-11-21) sends GET_CAPS with hold-to-talk on every (re)subscribe, decodes the
  audio while Assistant is held (ring follows the decoded level) and plays it back on release
  through miniaudio (picked "HDMI / DisplayPort Digital Stereo" via its PulseAudio backend).
  Works.
- With two D-Bus clients subscribed (StartNotify) to the same characteristic, each client
  received every notification twice.

### IR programming service (2026-11-22: a test code loaded, the remote sends it)

The remote sends no infrared now (phone camera: the soundbar's remote shows up, this one
doesn't). *Inferred:* no IR codes are loaded. It exposes the service the reference firmware
uses to load them:

| Characteristic | Flags on the remote | Reference firmware name |
|---|---|---|
| `d343bfc1-5a21-4f05-bc7d-af01f617b664` | write | Program Control |
| `d343bfc2-…` | write | Key ID |
| `d343bfc3-…` | write | Code |
| `d343bfc4-…` | write | Suppress |
| `d343bfc5-…` | notify | Key Event |

(`6c6f6701-…` has one readable characteristic, `6c6f6705-…`; not looked into.)

From the reference firmware (`refDesignRcu` `main`, `vendor/827x_ble_remote/app_ir.c`,
`app_ir.h`, `app_att.c`). The UUID values are defined in a header not read; the order of the
five characteristics matches. The Chromecast remote (TI chip, other firmware) follows it
as far as tested, see below.

- Program Control, 1 byte: `01` starts programming (clears the table), `00` ends it and
  commits to flash. 30 s timeout between writes.
- Key ID, 2 bytes big-endian, Android key codes: `0018` volume up, `0019` volume down,
  `00A4` mute, `001A` power, `00B2` input. At most 5 keys.
- Code, at most 300 bytes, may arrive in several writes (the total length is computed from
  the header): byte 0 type (`0` off, `1` one sequence, `2` repeating sequence, `3` first
  plus repeating sequence, other: two sequences alternating per press), byte 1 duty cycle in
  percent, bytes 2 to 3 carrier in units of 100 Hz, bytes 4 to 5 number of mark/space pairs;
  type 2 then has a repeat delay (2 bytes), types 3 and up the second sequence's pair count
  (2 bytes); then the pairs, 4 bytes each: mark and space as big-endian counts of carrier
  cycles. The Key ID is consumed by each Code write.
- Suppress: a list of key IDs (2 bytes each) that go over Bluetooth instead of IR; an empty
  write puts all programmed keys back on IR.
- Key Event (when notifications are on): 3 bytes per press of a programmed key, `00` down
  or `01` up, then the key ID. So the host still hears about a key that went out as IR.
- Codes are kept in flash and reloaded at start.

Test at 18:00:38, over bluez's D-Bus API as `deck` (MTU 247, so a code fits in one write;
script kept nowhere, the sequence is all there is to it):

1. `StartNotify` on Key Event.
2. Program Control `01`.
3. Key ID `00 b2` (Input, which the shell doesn't use).
4. Code `01 21 01 7c 00 08` + 8 × `0e d8 07 6c`: one sequence, 33 % duty, 38.0 kHz, 8 pairs
   of 3800 cycles on (100 ms) and 1900 off (50 ms). Not a real protocol, just easy to see.
5. Program Control `00`.

All writes were acknowledged. Pressing Input then **flickers in a phone camera** (reported),
and the remote notified `00 00 b2` on press and `01 00 b2` on release. Not checked: whether
Input still also sends its Bluetooth key while it carries a code, whether a code survives a
battery change, the other code types, Suppress.

Clearing, 18:04:12: Program Control `01`, then `00`, with no key in between (the reference
firmware keeps an empty table then). Acknowledged; Input **no longer flickers** (reported)
and its presses are no longer notified on Key Event.

### Waking the machine with the remote (2026-11-22)

Tried again after a Bluetooth mouse turned out to wake the machine. Result: not possible
over Bluetooth with this remote. Connected at suspend, it can't wake the machine (above);
disconnected at suspend, it wakes the machine by itself.

- A Bluetooth mouse (JLab GO Mouse, also LE HID like the remote) connected at suspend and
  lying still wakes the machine when used (16:11). So wake-on-LE works on this hardware.
- `btmon` trace, 16:36 to 16:48, remote held off with `bluetoothctl block`, discovery on
  (`bluetoothctl scan on`; one report per discovery cycle, about every 6 s):
  - **Left untouched for 10 minutes the remote never stopped calling.** 100 `ADV_IND`
    reports plus scan responses, no gap over 16 s.
  - **Every call is identical**: `ADV_IND`, connectable and scannable, flags `0x05` (LE
    Limited Discoverable, no BR/EDR), appearance Keyboard, data
    `02 01 05 03 19 c1 03 05 02 12 18 0f 18 10 ff e0 00 ff…`.
  - **Three OK presses (after 16:46:40) changed nothing**: same type, same data. The rate
    of its calls can't be read from this trace.
- So the adapter, which lets devices wake the machine by address only, can't tell a button
  press from the remote's idle calls.
- 16:30:19, suspended with the remote paired, not blocked and disconnected: the machine
  woke by itself at 16:30:30 (no button pressed, reported). The Bluetooth adapter (`1-5`)
  counted one wake event and the remote connected 2 s after the resume.
- 16:21:14, suspended by the power button while the remote was blocked: woke after 3.7 s,
  also with a wake event on the Bluetooth adapter.
- Both fit: a disconnected remote is always calling, and a call that reaches the suspend
  scan wakes the machine. The duplicate filter (above) is what keeps a remote that was
  connected at suspend from doing the same: its first call is spent before the machine
  sleeps. *Inferred:* the few seconds before the self-wake are the slow call rate meeting
  the suspend scan's 10 % duty cycle.
- Consequence: keep the remote connected when the machine suspends (the normal case).
  Waking with the remote needs another path: its IR side with a USB IR receiver, or CEC.
- bluez behavior met on the way (5.87):
  - `bluetoothctl disconnect` doesn't keep the remote away; it was connected again 5 s
    later. `block` does.
  - After a block of some minutes, `unblock` didn't bring the remote back although it was
    calling (16:29 and 16:48); `bluetoothctl connect` did at once, and so did a resume.
    After a 3 s block, `unblock` alone was enough.
  - `bluetoothd` crashed with SIGSEGV at 16:24:08, one second after the remote was blocked
    while `bluetoothctl scan on` was starting; systemd restarted it. Seen once; blocking
    with the scan already running was fine.
  - `dbus-monitor` on the device's path shows nothing while the device is blocked.
  - The daemon logs a `wake-policy` plugin looking for `/etc/bluetooth/wake-policy.conf`
    (absent); not looked into.
- The trace file can contain the remote's link key (it connected once during the trace); it
  was deleted after reading.

## Immich (photos.peterix.cz, checked 2026-11-21)

- Server: Immich **3.0.3** (`/api/server/version`, public), with smart search, faces, map,
  reverse geocoding, OCR enabled. API description per release:
  `open-api/immich-openapi-specs.json` in the immich repository at tag `v3.0.3`.
- Auth: header `x-api-key`. Each operation names its permission (`x-immich-permission`):
  `GET /albums`, `/albums/{id}` → `album.read`; `GET /memories` → `memory.read`;
  `GET /timeline/buckets`, `/timeline/bucket`, `/assets/{id}` → `asset.read`;
  `GET /assets/{id}/thumbnail` → `asset.view`; `GET /people…` → `person.read`.
- `GET /assets/{id}/thumbnail?size=` `thumbnail` | `preview` | `fullsize` | `original`.
- `GET /albums` gives name, `assetCount`, `albumThumbnailAssetId`, but **no assets**; an
  album's photos come from `GET /timeline/buckets?albumId=` (month buckets with counts), then
  `GET /timeline/bucket?albumId=&timeBucket=` per bucket, which answers in **columns**
  (`id[]`, `ratio[]`, `isImage[]`, `thumbhash[]`, …).
- `GET /memories?for=YYYY-MM-DD` gives that day's memories with their assets (width, height,
  type); `data.year` for "on this day".
- Orientation: some photos (e.g. in "London 2025") showed sideways in the viewer until Qt's
  `Image.autoTransform` (EXIF orientation; off by default) was turned on, so at least some
  `fullsize`/`preview` images keep the EXIF orientation flag. (A sample of 300 photos from
  other albums had none.) The thumbnail endpoint also defaults to `edited=false`, i.e. without
  rotations/crops made in Immich; the shell asks for `edited=true`.

### Place names (checked 2026-11-21)

Survey of everything the TV account sees: 13 albums, 7439 assets, 3776 with GPS.

- **Cause confirmed.** 1566 assets are labelled "Rinkeby". None is within 3.8 km of Rinkeby
  (median 5.2 km); about 1240 lie within roughly a kilometre of Blackeberg centre, the rest
  towards Grimsta, Vällingby and Hässelby. Another 134 labelled "Sundbyberg" are really in Södra
  Ängby and Blackeberg.
- Immich's lookup (`server/src/repositories/map.repository.ts` at v3.0.3): the nearest row of
  `geodata_places` within 25 km, no boundaries involved. The table is GeoNames `cities500.txt`
  (population ≥ 500 or an administrative seat) **minus feature codes `PPLX` and `PPLH`**
  (`PPLX`, "section of populated place", is kept only for Australia).
- Blackeberg is **not in `cities500`**. Of the area's entries there, Bromma, Tensta and
  Hässelby Villastad are `PPLX` and dropped, so the nearest surviving points are Rinkeby,
  Sundbyberg, Kista, Solna and Stockholm. (With `PPLX` kept, the same photos would read
  Bromma / Hässelby Villastad / Tensta.)
- Recomputing "nearest `cities500` point without `PPLX`" from each asset's GPS reproduces
  Immich's label for 3355 of 3776 assets, among them all but one of the 2749 Swedish ones.
  The rest are mostly Czech places (Prague's districts, Vranov) where today's GeoNames dump
  differs from the snapshot inside the Immich image.
- Where Blackeberg does exist:
  - full GeoNames (`SE.zip`, 28 471 populated places): `PPLX`, population 0, like Råcksta,
    Södra/Norra Ängby and Vällingby;
  - OSM: a `place=suburb` **node**. No boundary polygon exists for it; the only polygon in the
    area is the borough, "Bromma stadsdelsområde" (`admin_level=9`).
- Nearest-point lookup against either finer set fixes the labels: the 1566 "Rinkeby" assets
  become Blackeberg ×1260, Grimsta ×118–139, Hässelby gård/strand ×110–130, Vällingby ×24–36,
  Råcksta ×16. For the Swedish assets the median distance to the chosen point is 0.3–0.4 km
  (Immich's labels, all countries: 2.8 km). Side
  effect: the inner city splits up too ("Stockholm" → Södermalm, Riddarholmen, Norrmalm… with
  GeoNames; Zinkensdamm, Skanstull, Klara… with OSM), so a label needs the city next to the
  district.
- `GET /timeline/bucket?…&withCoordinates=true` adds `latitude[]` / `longitude[]` columns, so
  a lookup in the shell costs no extra requests.
- Immich re-imports its place data on start when `geodata-date.txt` in `/build/geodata`
  (`IMMICH_BUILD_DATA`) differs from the date stored in the database; existing assets keep
  their names until metadata extraction runs again.
- Options weighed: a custom `cities500.txt` mounted into the Immich container (fixes every
  client, but splits Explore → Places into districts for everyone and is unofficial);
  Immich ReverseGeo (matches by boundary polygon, so it can't produce Blackeberg, and needs
  database write access); a lookup in the shell. **Chosen: the shell** (`src/PlaceLookup.*`,
  `make-places.py`): all GeoNames populated places of Sweden and the Czech Republic, each
  with its municipality, labelled "District, City".
- Result over the same albums (the shell's client code run headless on gabecube): no
  "Rinkeby" left; Blackeberg, Stockholm ×1293, Södermalm, Stockholm ×318, Grimsta,
  Stockholm ×117…; Prague and Brno show their districts; Austria, Poland and Denmark keep
  Immich's names. 45 091 places load in 18 ms; a lookup takes about 4 µs.
- GeoNames models the two countries differently: a Swedish municipality is `admin2` and
  its record is named "Stockholms Kommun"; a Czech one is `admin3` with a plain name
  ("Brno"), and Prague is a region of its own (`admin1` 52).

## Video playback in the shell (2026-11-21)

- SteamOS ships ffmpeg 8.1.2 and Qt Multimedia 6.11.1 with the ffmpeg backend; mpv and
  gst-libav are not installed. Mesa provides VA-API for the GPU.
- Immich `GET /assets/{id}/video/playback` answers Range requests (206); for a phone video it
  served a transcoded MP4 (104 MB vs. 81 MB original).
- Qt's media player can't send custom headers, so the shell proxies through 127.0.0.1
  (`ImmichMediaProxy`). Played fine, sound included: 1080p30 clips and a 3840x2160 h264
  at 77 Mb/s.
- Hardware decoding not confirmed: `libva` was loaded in the shell, but
  `radeonsi_drv_video.so` wasn't mapped when checked after playback. Check during playback if
  4K ever stutters. Harmless log noise: VDPAU probing for `libvdpau_nvidia.so`, and a
  `spaVisitChoice: parse error` from Qt's PipeWire audio about the HDMI sink's IEC958 formats.

## The shell in use

- 2026-11-21: enabled as the default interface (`./deploy.sh --enable`). Confirmed: launching
  a game from the shell, quitting it and landing back in the shell; suspend and resume; a full
  Gaming Mode restart (Steam restarting included). Steam recreates its virtual pad after a
  game and after resume; the shell picks it up again.
- 2026-11-21, 23:30: after waking from 1.5 h of sleep (no network yet), Steam's menu opened
  and its UI stopped responding: a frozen, partly blurred screen. Steam's watchdog killed the
  webhelper at 23:32:25 ("killing unresponsive browser", core dump) and reloaded its UI at
  23:32:33. The shell had stepped aside normally. *Inferred:* a Steam bug, possibly tied to
  waking without network.
- 2026-11-22: the screensaver sometimes started with a black screen, seen when it started
  over YouTube. Cause: it covered the screen with black at once, then fetched its order and
  the first full-size photo (never cached: each run starts on a new random photo). Fixed by
  preparing the next run when one ends and fading in once the first photo is up.
- 2026-11-22: Steam's UI hang is a pattern, not a one-off. Four times so far (11-21 17:17 and
  23:32, 11-22 10:32 and 10:45) Steam's webhelper logged "killing unresponsive browser" and
  dumped core, each 45 s to 2 min after Steam's main menu was shown (`MainMenu … WasHidden 0`)
  following a stretch with the shell on screen (11 min to hours). After the reload Steam works,
  and reopening it within seconds is fine (10:46:53). Not tied to resume: 10:45 came 55 min
  after waking. Steam never logs its Big Picture window as hidden (`SP BPM … WasHidden 1`) while
  the shell covers it, nor did it for a game launched from the shell. Cause unknown.
  `~/steam-hang-watch.sh` (transient user unit `steam-hang-watch`, gone after a reboot) records
  the busiest threads and the webhelper processes' wait states for 60 s whenever the menu is
  shown, into `~/steam-hang-watch.log`. Stacks need root (`ptrace_scope` 1; `gdb` and
  `eu-stack` are installed).
- 2026-11-22, evening: the watcher caught two hangs (12:13:25, killed 12:18:18; 21:00:08,
  killed 21:01:07) among 20 menu openings that day; the other 18 were fine.
  - In a healthy opening Steam's webhelper processes sit idle (waiting in `poll` or `futex`)
    and nothing of Steam's is among the busiest threads.
  - In both hangs three webhelper processes run flat out for the whole recorded minute: the
    UI's renderer at up to 100 % CPU, and the browser and GPU processes at 60 to 99 %, mostly
    not waiting on anything. So Steam's UI is spinning, not blocked.
  - Steam ends it itself: "killing unresponsive browser" (the renderer gets SIGSEGV and dumps
    core), then a new renderer starts and the UI is back. `coredumpctl info <pid>` shows the
    killed thread's stack, all inside `libcef.so` without symbols; the core file itself needs
    root.
  - The 21:00 one was the first opening from a managed app (the Steam button with Jellyfin
    on screen); the shell stepped aside as designed and Home brought it back 14 s later while
    Steam was still spinning. The 12:13 one was opened from the shell. No common trigger
    found: not the time since the last opening (longer gaps were fine), not resume.
  - Reported by the user the same evening: it also happens inside Steam, with neither the
    shell nor a managed app involved, and seems to start when the side menu opens. That
    fits the recordings (every hang begins at `MainMenu … WasHidden 0`) and takes the
    shell's screen handoff out of the list of suspects: *inferred*, a bug in Steam's own
    menu.
- 2026-11-22, late: a watchdog for it, `system/steam-ui-watchdog` (decided with the user:
  detect the hung process and kill it sooner than Steam does).
  - The recordings separate cleanly. 24 menu openings recorded that day, 3 of them hangs
    (12:13, 21:00, 21:31; the last one from inside Steam). In each hang the main thread of
    one webhelper page process was at 85 % or more in 26 to 30 of 30 consecutive samples
    (about a minute). In the 21 healthy openings no webhelper thread reached 85 % in any
    sample; the highest was 58 %.
  - The watchdog reads the main thread's CPU time of every `steamwebhelper` process once a
    second and kills (SIGKILL) a page process that stays at 90 % of a core or more for 15 s.
    Page processes are the helpers started by another helper that have no children of their
    own: not the main browser process, not the zygotes. Processes younger than 30 s are left
    alone, and after a kill it waits 20 s.
  - Tested in a container against a fake tree of processes named `steamwebhelper` (main,
    zygote, one spinning and one idle page process): only the spinning one was killed, an
    idle tree was left alone. Installed on gabecube at 22:13 as a user service. Not yet seen
    acting on a real hang.
  - The diagnostic watcher is gone (the machine was rebooted at 21:57); its log,
    `~/steam-hang-watch.log`, is kept on gabecube as material for a report to Valve.
- 2026-11-22: with the screen off (`drm_sleep_external_screen 1`, HDMI still "connected") the
  HDMI audio sink is gone: PipeWire has only "Dummy Output" (`auto_null`). Sound can't play
  while the shell has the screen switched off this way.

## YouTube (2026-11-22)

- SteamOS ships Qt WebEngine 6.11.1 (`qt6-webengine`, `/usr/lib/qt6/QtWebEngineProcess`);
  added to the toolchain image.
- `youtube.com/tv` with a Tizen smart-TV user agent gives the TV interface in a
  `WebEngineView`; sign-in with a code at youtube.com/activate worked, and the "Who's
  watching?" account picker comes up at start.
- The account picker's address is the same as the home screen's (`https://www.youtube.com/tv#/`;
  only `/tv` and `/tv#/` were logged on the way there). Inspected with Chromium's DevTools
  (`QTWEBENGINE_REMOTE_DEBUGGING=127.0.0.1:9222` through an SSH tunnel): the picker is a
  visible `ytlr-account-selector` element (custom elements are `ytlr-*`/`yt-*`), absent
  once an account is chosen.
- The remote's YouTube key reaches X11 as `XF86Launch1`, keycode 156 (after the hwdb remap
  to `prog1`); a root grab on it works like Home.
- SponsorBlock: Qt WebEngine 6.11 can load Chrome extensions (`QWebEngineExtensionManager`,
  since 6.10), but the SponsorBlock extension targets the desktop site; the TV-interface
  projects (TizenTube, youtube-webos) carry their own SponsorBlock code. Decided: our own
  script. The API answers `GET /api/skipSegments/<4 hex of sha256(id)>?categories=[…]&actionTypes=["skip"]`
  with a list of `{videoID, segments: [{segment: [start, end], category, …}]}` for every video
  under that prefix (checked with curl). Injection and skipping not yet seen working on
  gabecube; a web view wouldn't load in the toolchain container to test it there.
- YouTube Music has no TV website of its own that we found; on TVs it is a Music tab inside
  the YouTube app (YouTube's blog), so presumably inside `youtube.com/tv` too (not checked).
- Volume: the remote's volume keys change the sound while the shell is on screen, without
  the shell doing anything (confirmed by use). *Inferred:* Steam handles them. Mute did
  nothing (reported), so the shell now grabs it and mutes the output itself.
- SponsorBlock seen working on gabecube (11:31): a video with 3 segments, two sponsor
  segments skipped, logged by the injected script. So the user script, the application-world
  hand-over and the `#/watch?v=` address all work as assumed.
- The shell's web engine has no separate GPU process (zygotes, one renderer, one utility
  process): Qt WebEngine runs the GPU thread inside the shell. YouTube's interface looks as
  if some effects were missing (reported); cause not looked into yet (the TV user agent we
  send, or how the web view renders).
- YouTube's interface looked as if effects were missing because of the user agent. Seen with
  Chromium's DevTools on the page: `ytcfg.data_.LIVING_ROOM_APP_QUALITY` was
  `TV_APP_QUALITY_LIMITED_ANIMATION` and `environment.feature_switches.enable_animation` false
  (brand Samsung, model SmartTV, from our Tizen 7.0 user agent). Drawing was fine: WebGL
  reports ANGLE on radeonsi (hardware), 2560x1440 at device pixel ratio 1, `backdrop-filter`
  supported. Loading `/tv` under other user agents (DevTools override), all got
  `TV_APP_QUALITY_FULL_ANIMATION`: PlayStation 5 (Sony), Xbox Series X (read as "Xbox 360"),
  LG webOS 23 (adds LG styles and a pointer remote), a Cobalt-format one naming Valve /
  SteamMachine (generic TV, plus Lottie animations), and a Chromecast one, which switched the
  client to `TVHTML5_CAST` and came up signed out with a Cast prompt. Chosen: the Cobalt-format
  Valve one. Sign-in survived the change.
- What the page knows about the video playing: `document.querySelector(".html5-video-player")`
  has `getPlayerResponse()`, whose `videoDetails.musicVideoType` was `MUSIC_VIDEO_TYPE_UGC` for
  a music video from a mix (`#/watch?v=…&list=RD…`), and `navigator.mediaSession.metadata`
  has title and artist. An ordinary video (a 17-minute science video) has no
  `musicVideoType` at all, and its `mediaSession` metadata has the title and the channel.
- Playback is capped at 720p under the Valve identity: `getAvailableQualityLevels()` ends at
  `hd720` and the debug text says `optimal_format: 720p`, although the stream list offers up
  to 2160p60 (VP9 and AV1), the player knows the viewport is 2560x1440,
  `MediaSource.isTypeSupported` accepts everything up to 2160p60 and
  `mediaCapabilities.decodingInfo` says smooth and power-efficient for all of it. No dropped
  frames at 720p. *Inferred:* YouTube caps by the device it thinks this is. Not known whether
  the Tizen identity had the same cap.
- 4K on the current monitor (2026-11-22): the EDID that reaches the Steam Machine (EDID 1.3,
  "A409U", made 2015) offers 3840x2160 only at 30 Hz (297 MHz) and 2560x1440 at 60 Hz
  (241.5 MHz); the CTA block stops at 1080p60 and has an HDMI 1.x vendor block only (no HDMI
  Forum block, no 4K60 modes). The kernel lists a 3840x2160 mode; gamescope's list tops out at
  2560x1440@60. So over this path 4K60 isn't on offer: either the monitor input (or its mode
  setting) or the HDMI switch is limited to HDMI 1.4.
  Later the same day, with the HDMI switch taken out (reported): the same EDID, so the limit
  is the monitor's input, not the switch. While re-plugging, the connector was detected and
  dropped twice within a second (12:12), then stayed "disconnected" until the cable or input
  was sorted out (12:20); gamescope picked 2560x1440@60 again by itself.
  13:18, monitor moved to DisplayPort (`DP-1`), soundbar plugged into the HDMI port: over
  DisplayPort the monitor offers 3840x2160 at 60 Hz (533 MHz), and gamescope's mode list now
  starts with `3840x2160@60`, but it selected 2560x1440@60 (as before). gamescope composes a
  full 2560x1440 frame (screenshot), while the monitor shows it as a smaller rectangle in the
  middle (reported): the monitor isn't scaling the 1440p signal up on this input. Sound goes
  to the monitor over DisplayPort (one sink, "HDMI / DisplayPort Digital Stereo (HDMI 4)").
  The soundbar on `HDMI-A-1` isn't detected at all ("disconnected", no EDID). *Inferred:* its
  HDMI port is an output for a TV's ARC, not an input.
- The 720p cap, found and fixed (2026-11-22, on the 4K screen). Not the identity: the old
  Tizen one and a PlayStation 5 one were capped the same. Wrapping the page's capability calls
  showed the player's questions (about 80 while starting a video): besides real ones it asks
  `MediaSource.isTypeSupported` things no device can do, `…; width=99999`, `…; height=99999`,
  `…; eotf=catavision`, `…; cryptoblockformat=invalidformat`, `…; decode-to-texture=nope`,
  and Chromium said true to all of them (it ignores parameters it doesn't know). With a
  wrapper that answers those parameters (false beyond the screen's pixels, 60 fps, bt709) the
  quality levels went from `hd720` to `hd2160`. Deployed as `qml/mediacaps.js`: a video
  reached 3840x2160 (format 401, AV1) within 45 s, 0 dropped of 1500 frames, the shell at
  8 % CPU and the page's process at 5 %, libva loaded in the shell. *Inferred:* decoding runs on
  the GPU. Widevine isn't available (`requestMediaKeySystemAccess` rejected), which only
  matters for bought or rented films. Shell memory while playing 4K: 574 MB plus 358 MB for
  the page's process.
- Background music (decided 2026-11-22). Music keeps playing when YouTube is left, anything
  else pauses; what is music is YouTube's `musicVideoType`, not the Music section (music
  uploaded as ordinary videos carries the mark too, as far as YouTube recognises it); if the
  mark can't be read the video pauses. The remote has no play/pause key, so the top bar gets a
  now-playing item (OK toggles pause) and the YouTube button returns to it. Screen off with
  music is a black picture, because switching the signal off drops the audio sink (see
  above). Starting a game from the shell asks (pause the music, keep it, cancel). Not built:
  telling apart "other sources" outside the shell (a game's own sound, Steam). Open: whether
  YouTube really keeps playing with the page item at opacity 0, and what the hidden 4K
  decoding costs under a game.
  13:56, deployed: it does keep playing at opacity 0 (music from a mix, the shell on the
  Photos place, title in the top bar), with the shell at 10 % CPU and the page's process at
  5 %. The idle log showed "music is playing" / "music stopped" flipping several times within
  two minutes: the player reports not playing for a moment between tracks. Hence a 20 s
  grace before the music counts as stopped (otherwise a black screen would lose its signal
  between two tracks).
- Shell at other resolutions (decided 2026-11-22): scale the whole UI with Qt's scale factor
  from the X screen height (design height 1440) rather than a scale transform in QML, which
  would blur the web view and text. Not yet seen at 4K: whether gamescope's X screen follows
  the output resolution when Steam switches it is the open point (at 1440p output the X screen
  is 2560x1440).
  13:29, output switched to 3840x2160@60 in Steam's settings (over DisplayPort): the X screen
  is 3840x2160, the shell started with scale 1.50, and a gamescope screenshot is 3840x2160
  with the UI in the same proportions as at 1440p. So the X screen does follow the output,
  and the picture fills the monitor (reported).
  The restart on a resolution change wasn't exercised (the switch happened before the deploy).
- Soundbar over Bluetooth (2026-11-22, until the TV arrives): it is the default sink
  (`bluez_output.…`), next to the DisplayPort audio sink. "Turn off controllers" leaves it
  alone: it only disconnects bluez devices whose icon is `input-gaming`.
- Steam's menu opened at 11:17 and 11:43 without a hang (the shell had been on screen for 7
  and 19 minutes); `~/steam-hang-watch.log` has those as a healthy baseline.

## Suspend ends after 5 seconds: the wireless mouse receiver (2026-11-22)

Seen while testing background music: the black screen with sound, the signal going off 20 s
after the track ended and the suspend 2 minutes later all happened as intended, then the
machine resumed by itself and the shell came back on screen.

| Suspend | Resume | Slept | Setup | Requested by |
|---|---|---|---|---|
| 01:57:06 | 02:14:13 | 17 min | monitor on HDMI | shell (idle) |
| 03:52:05 | 09:50:55 | 6 h | monitor on HDMI | not the shell |
| 13:02:49 | 13:02:54 | 5 s | monitor on DisplayPort | Steam (power button) |
| 15:38:08 | 15:38:14 | 5 s | DisplayPort, soundbar on Bluetooth | shell (idle) |
| 15:47:09 | 15:47:15 | 5 s | same | shell (idle) |
| 15:50:41 | 15:50:47 | 6 s | DisplayPort cable pulled | `systemctl suspend` over SSH |
| 15:51:39 | 15:51:45 | 5 s | cable pulled, soundbar disconnected | same |
| 15:53:42 | 15:53:48 | 6 s | cable pulled, soundbar back on Bluetooth; wake sources snapshotted | same |
| 15:55:50 | 15:56:17 | 26 s | receiver unplugged 3 s earlier; ended by the power button | shell (idle) |
| 15:56:38 | 16:01:59 | 5 min 21 s | as 15:53, **mouse receiver unplugged**; ended by the power button | same |
| 16:08:28 | 16:11:43 | 3 min 14 s | receiver unplugged, mouse on Bluetooth, switched on, lying still; ended by using the mouse | same |

- Suspend is `s2idle`. Of the 5 seconds about 3 are the kernel going down and coming up, so
  the machine really sleeps for about 2.
- **Not the monitor:** it also happens with no display connected. (The first guess was the
  monitor toggling hot-plug on DisplayPort; gamescope does see `DP-1` disconnect and
  reconnect after each resume, but that is an effect.)
- **Not the soundbar's Bluetooth link:** it also happens with the soundbar disconnected, and
  the Bluetooth adapter (`1-5`) counted no wake event in the 15:53 snapshot. (`bluetoothd`'s
  "Controller resume with wake event 0x0" proves nothing: it says the same after the
  Bluetooth mouse woke the machine at 16:11.) The soundbar
  reconnects by itself after the resume.
- The 13:02 one is a different case: the power button (`PNP0C0C:00`) has an event inside
  that suspend, so a second press ended it.
- `/sys/power/pm_wakeup_irq` after the short sleeps, in order: 1 (`i8042`), 7
  (`pinctrl_amd`), 9 (ACPI), 9, 9. It doesn't single out a device.
- Wake sources (`/sys/class/wakeup/*`, readable without root) that counted events during the
  15:53 suspend, in order of their last change: `serio0` (the `i8042` keyboard port, +1),
  the USB controller `0000:07:00.3` and its ACPI device (+2, +1), then one second later the
  bridge to the Wi-Fi card `0000:00:02.2` (+2) and **USB device `1-2`, the JLab GO Mouse
  receiver (+1)**. Interrupts: IRQ 1 +8, IRQ 7 +2, IRQ 9 +5, GPIO pin 58 +1.
- **The cause: the wireless mouse receiver** (JLab GO Mouse, USB). With it unplugged and
  nothing else changed, the machine stayed asleep until the power button was pressed, and
  the USB controller counted no wake event in that suspend. *Inferred:* it signals a
  wake-up right after the bus is suspended. It sits on that USB controller, has wake-up enabled, and counted one event
  in that suspend (5 before it, after 4 short sleeps). It was plugged in during the long sleeps too, so something about
  it changed around midday: the mouse was switched on then (reported). The receiver stays
  unplugged; mouse and keyboard use Bluetooth instead. With the mouse connected over
  Bluetooth and lying still the machine stays asleep, and using the mouse wakes it: the
  Bluetooth adapter (`1-5`) and the USB controller count a wake event. To keep the mouse
  plugged in, its `power/wakeup` would have to be set to `disabled` (root, e.g. a udev rule);
  not done.
- Also wake-enabled: the Steam Controller Puck (`1-3`), the Bluetooth adapter (`1-5`) and
  CEC (`cros-ec-cec`, with `wake_tv`/`suspend_tv`/`allow_standby` set in
  `~/.config/cecd/config.d/`).
- The timer of `systemd-run --on-active=3` fired 48 s late (timer accuracy); a plain
  `systemd-run --user sh -c "sleep 3; systemctl suspend"` is on time.

## Screen stayed dark after a wake-up (2026-11-22)

- 17:00:31 the shell suspended the machine from its screen-off state (signal off through
  `gamescopectl drm_sleep_external_screen 1`). 17:42:04 it was woken; the shell went to
  Active and sent `drm_sleep_external_screen 0` within 10 ms of the kernel's "suspend exit".
  **The screen stayed dark.**
- For the next five minutes `DP-1` showed `connected` but `enabled=disabled`, `dpms=Off`:
  gamescope picked the connector and a mode again and again (the monitor dropping off and
  coming back: 17:42:04, 17:42:48, 17:42:50 to 17:43:14, 17:46:59, 17:47:02) without ever
  driving it. A power-button sleep in between (17:44:21 to 17:44:27) changed nothing; the
  shell was Active by then and sent nothing on that resume.
- 17:47:15, `gamescopectl drm_sleep_external_screen 0` sent by hand: the connector was
  enabled as soon as the monitor came back (17:47:27) and the picture returned (reported).
- *Inferred:* the first "screen on" went unheeded because it arrived while gamescope was
  still coming out of suspend. The command's exit code was not checked, so whether it failed
  outright is unknown. The other wake-ups from screen-off today (all after sleeps of
  seconds to minutes, same monitor on DisplayPort) brought the picture back.
- Change: the shell sends "screen on" on waking and after every resume, repeats it three
  times two seconds apart, and logs a failing `gamescopectl`.

### The same evening: the monitor's own deep sleep (19:39)

With the repeated "screen on" deployed (18:42), the screen again stayed dark after a wake-up,
this time without any suspend in between.

- 19:23:19 the shell switched the signal off (idle). `DP-1` stayed `connected` for 15 minutes,
  then at 19:38:43 to 19:38:46 dropped, came back for 2 s and dropped for good: `disconnected`.
- 19:39:34 Home was pressed; the shell went to Active and sent "screen on" (no failure
  logged). Nothing to drive: gamescope had no connected output.
- 19:41:28 `DP-1` came back and was `enabled` at once; the picture stayed.
- So the monitor (CRO A409U on DisplayPort) goes into a deep sleep after 15 minutes without
  a signal, drops off the link and only shows up again now and then. Until it does, nothing
  on the machine can wake it without root (forcing the connector on in sysfs; untried).
  Whether a button on the monitor was pressed at 19:41:28 is not known.
- This also changes the reading of the 17:42 case above: the long wait was probably the
  same deep sleep. What still differs is that there the monitor was `connected` for 43 s and
  24 s at a time without being driven, while here it was driven the moment it appeared;
  that part fits the lost "screen on" and its repetition having helped. Not proven.
- Within the first 15 minutes of screen-off the monitor wakes at once (earlier wake-ups
  today). Over HDMI on the old switch this was never seen.

## Jellyfin Desktop as a plain folder (2026-11-22)

Decided by the user: no Flatpak or anything like it; binaries in a folder. Recipe in
`apps/jellyfin-desktop/`.

- The project's AppImage (v2.1.0-pre2, built with Qt 6.12) doesn't run on SteamOS's Qt
  6.11.1: the binary and its MpvQt library need 6.12 (tried by the user). The source only
  asks for Qt 6.0.
- Built from source (tag `v2.1.0-pre2`, MpvQt from the bundled submodule) in an image on top
  of the toolchain image, with `mpv` 0.41.0, `extra-cmake-modules` and `patchelf` added from
  SteamOS's repositories. No source changes needed.
- gabecube has no mpv. Of everything the player and `libmpv` link to, SteamOS 3.9.5 lacks the
  packages `mpv`, `mujs`, `libcdio`, `libcdio-paranoia`, `libsixel`, `libxpresent` and
  `uchardet`; their libraries go into `lib/` (about 4 MB). `libmpv` names `libmujs.so` by its
  full path, so that entry is rewritten with `patchelf`. The binary gets an RPATH (not
  RUNPATH) of `$ORIGIN/lib`, which also covers what `libmpv` loads.
- Result: a 6 MB folder, `~/apps/jellyfin-desktop` on gabecube. `ldd` finds every library and
  `--help` works. Started with `--tv --platform offscreen` it runs until stopped: Qt 6.11.1,
  all components up except `display` (expected without a screen), the web view created, its
  web extension loaded from the binary's resources.
- Not tested yet: on the TV at all (window, TV layout with the remote, sign-in, playback,
  hardware decoding, HDR, audio), and how the shell starts it and gets the screen back.

### On the TV (2026-11-22, evening)

Started inside the session (`systemd-run --user` with the session's environment file,
`--platform xcb`) and given the screen by hand, the way the shell takes it: its window tagged
`STEAM_GAME=2113929218` with `xprop`, that id put first in `GAMESCOPECTRL_BASELAYER_APPID`.
gamescope focuses it and resizes the window to 3840x2160.

- TV layout, signed in, 1080p H.264 with E-AC3 5.1: **plays** (reported). `--scale-factor 2`
  makes the interface a sensible size at 4K; without it it is tiny.
- **Typing doesn't work in `--tv`**: the player takes every key and turns it into a remote
  action (`resources/inputmaps/keyboard.json`): letters, digits and `. : _` pass, Backspace
  is "back", `/` and `-` aren't mapped. Signing in with `--desktop` and a keyboard works, and
  the sign-in carries over to `--tv`.
- Remote: arrows, OK and Back work; Left and Right seek during playback (reported).
- Steam Controller: SDL opens the raw controller through HIDAPI as "Steam Controller" (22
  buttons), for which the player has no key map, so nothing happens. With
  `SDL_JOYSTICK_HIDAPI=0` and `SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD=1` (what the
  shell sets for itself) it sees "Microsoft X-Box 360 pad 0" (11 buttons, 6 axes), Steam's
  virtual pad; no built-in map matches that name either. A map in the profile's `inputmaps/`
  (`apps/jellyfin-desktop/inputmaps/steam-virtual-gamepad.json`) makes it work (reported,
  bumpers seek). The sticks are left unmapped: a sideways push also fires "up" or "down" and
  focus jumps to another control.
- **Home doesn't return to the shell.** The key reaches the shell, but the shell counts any
  foreign id in the base layer list as a running game and never takes the screen from one.
  Switching by rewriting the list by hand works both ways (shell first, or player first).
- The player registers on MPRIS (`org.mpris.MediaPlayer2.JellyfinDesktop.profile_<id>`):
  `PlaybackStatus` reads "Playing"/"Paused" and `Pause` pauses it. Usable by the shell for
  Home and for idle.
- Logs: at `info` and `debug` the web client's console line "Stored JSON credentials" (the
  stored sign-in) is written to the profile's log. A level passed once is remembered
  (`"logLevel"` in `jellyfin-desktop.conf`), so it has to be started with
  `--log-level error`. The log files that held it were deleted.
- Not done: the shell starting it, a tile, Home, pausing, idle. It runs as a transient user
  unit until stopped or the session ends.

### In the shell (decided 2026-11-22)

Jellyfin becomes a "managed app": its own user service, shown by the shell (design in
`shell/DEVELOPMENT.md`). Decided with the user:

- Home pauses it and keeps it running; ten minutes later it is quit (the rule YouTube has).
  Rejected: quitting at once (slower to return, loses the place in the menus).
- The screensaver starts over it when it sits paused or untouched (OLED). Rejected: treating
  it like a game and never interrupting.
- Sign-in stays a manual one-time step with a keyboard. Not built: a Settings entry for it.
- A service rather than a child process of the shell, so a deploy doesn't end a film; the
  shell picks a running one up again.

Added the same evening, asked for by the user: the remote's Netflix button opens Jellyfin, a
dot on a tile marks a loaded app, and Back on Jellyfin's start screen returns to the shell.

- Back at the top: Jellyfin's web client calls `appHost.exit()` when Back is pressed and
  `appRouter.canGoBack()` is false, but only if the host lists the feature `exit`
  (`jellyfin-web`, `src/scripts/inputManager.js`). Jellyfin Desktop lists `exitmenu` only, so
  nothing happened. Chosen: patch its `native/nativeshell.js` to list `exit` and to run a
  profile script from `exit()`, which calls the shell over the session bus; the player stays
  loaded. Rejected: letting `exit()` quit the player (no shell change needed, but a few
  seconds to reopen and unlike Home). The menu's "Exit" goes the same way now. Confirmed on
  the TV.
- Controller presses in the shell reached the hidden player (A resumed a paused film in the
  background, reported): the player reads the virtual gamepad through SDL's joystick API,
  which knows nothing of window focus. While the shell or Steam is on screen the X input
  focus is on their window (`xdotool getwindowfocus`), so the player can tell. Fixed with a
  second patch: input from anything but the keyboard and the socket is dropped while the
  player has no focus window. Freezing the hidden player instead was rejected: its unread
  controller events would be delivered when it thaws.
- Left stick, asked for by the user. The player turns each axis into a key on its own (pressed
  beyond half deflection, released under about a third), which is why a sideways push also
  fired "up". Third patch: within a stick (axes 0/1 and 3/4) an axis isn't pressed while its
  partner is, or while the partner is pushed further. The key map has the left stick again.

## Photo videos were silent (2026-11-22)

Reported by the user after the soundbar had gone back to Bluetooth: videos in Photos played
without sound. The viewer used QML's `Video`, whose built-in audio output takes the default
device once, when it is created; the shell had started while the monitor's DisplayPort sink
was the default (which that monitor doesn't play), and the Bluetooth sink became the default
later. *Inferred* from that, not seen in a trace: no video was playing when I looked. Changed
to an `AudioOutput` that follows `MediaDevices.defaultAudioOutput`. Not confirmed on the TV at
the time of writing.

## Screensaver over a playing YouTube video; activity model (2026-11-23)

Reported by the user: the screensaver came up while a YouTube video was playing.

- The log: a video started at 09:32:18, the screensaver at 09:37:18, 09:42:32 and 09:47:38,
  each exactly five minutes after the last input. So nothing held the idle time back during
  that video, while earlier videos that morning did.
- A playing video wasn't a state in the idle logic. A 30 s timer in `Main.qml` called
  `activity()` while `WebEngineView.recentlyAudible` was true for YouTube. *Inferred, not
  measured:* that flag drops in every quiet stretch of a video and each drop restarted the
  timer, so in a video with pauses in the sound it never fired.
- The user's model, adopted: **input**, **foreground** activity (something being watched)
  and **background** activity (music). `IdleController` now has `watching` for the
  foreground next to `audioPlaying`; the timer is gone. For YouTube it follows the page's
  player state (`playing`, read every second), no longer the sound.
- Input and foreground stay separate clocks. The use the user named for that: a sleep timer
  that counts from the last input even while something plays. Not built.
- Also changed: screen off (Power) now pauses a playing YouTube video, as it already did for
  Jellyfin. Music is left playing.

## One-handed controller, video seeking (decided 2026-11-22)

Asked for by the user:

- The right stick navigates like the left one, in the shell (YouTube included, it gets the
  shell's key events) and in Jellyfin (its key map): held as a remote, the right stick is on
  the side of the A button, so one hand does.
- Photo videos get a progress bar and seeking. Chosen: while a video is loaded, Left and
  Right seek, and Back first leaves the video; before, Left and Right went to the next
  photo even during a video. Not asked for explicitly in that form; easy to change back.

## Albums by year (decided 2026-11-22)

Asked for by the user: albums in groups by the year of their newest photo, sorted within a
group, the newest album at the top left; modelled on MultiMC's groups. And rows keep an
"intended column": from column 5 of a full row, Down into a row of three lands on its
third, Down again into a full row lands on column 5 again; only Left and Right change the
intended column.

- This gives up "positions never reorder" for albums on purpose: an album moves to the front
  when it gets a new photo.
- Immich's `/albums` gives `endDate` (and `startDate`, `lastModifiedAssetTimestamp`) for every
  album with photos: ISO with milliseconds, UTC. 13 albums on the TV account, 9 with their
  newest photo in 2026 and 4 in 2025.
- The screensaver's album picker in Settings lists the albums in the same new order.

## Joy-Con: who takes it when it connects (2026-11-23)

Start of the Nintendo controller work. The Switch, its dock, the dongle and the HDMI switch
are disconnected; the Joy-Cons sit on a standalone charger.

What the system has, before any controller:

- Kernel 7.2.7-valve2: `CONFIG_HID_NINTENDO=m`, `CONFIG_NINTENDO_FF=y`, `CONFIG_HIDRAW=y`,
  `CONFIG_UHID=m`, `CONFIG_HID_BPF=y`. `hid_nintendo` is loaded at boot on purpose:
  `/usr/lib/modules-load.d/hid-preload.conf` lists it and `hid_playstation` "so they have
  first claim", against a race that makes Steam fall back to evdev instead of hidraw.
- Every hidraw node is open to the `deck` user: `70-steam-jupiter-input.rules` has
  `KERNEL=="hidraw*", TAG+="uaccess"`. `60-steam-input.rules` names the Pro Controller
  (057e:2009) but no Joy-Con; it doesn't matter because of the blanket rule. A program of
  ours needs no udev rule and no root.
- `/etc/udev/rules.d` (empty) and `/etc/modprobe.d` exist, so a rule or a blacklist of our
  own has a place, with sudo.
- No `joycond`. `hidapi` 0.15.0, SDL 3.4.12 and `sdl2-compat`, bluez 5.87, `inputplumber`
  0.78.0 installed but inactive.
- Bluetooth adapter: Valve's own (USB 28de:1401, `btusb`), central and peripheral roles.
- No emulator is installed on gabecube. Under `~/Games/Emulators/Switch/`: `ringfit/ROM.xci`
  (3.3 GB, with the card's ID and certificate files), `keys/22.5.0`, `firmware/Firmware.22.5.0.zip`
  and `sdcard/Nintendo` (43 GB). The brief says Ryujinx 1.3.3 runs the dump; no Ryujinx
  is on this machine now, and where that test ran isn't recorded.

The right Joy-Con (057e:2007), paired from the command line (sync button held, then
`bluetoothctl --agent=NoInputNoOutput pair`, `trust`, `connect`; classic Bluetooth HID, no
PIN):

- **Three programs take it at the same moment**, within two seconds of the connection:
  1. The kernel's `nintendo` driver binds it: reads the calibration, sets the player 1 light,
     and creates two input devices, `Joy-Con (R)` (buttons and stick, with a `js` node) and
     `Joy-Con (R) (IMU)` (motion), plus `hidraw5`.
  2. Steam opens `hidraw5` with its own driver ("Controller using HIDAPI driver … Nintendo
     Controller subtype 2"), loads its `controller_switch_joycon_right` layout and adds one
     more virtual `Microsoft X-Box 360 pad`.
  3. Our shell opens the kernel's `Joy-Con (R)` event device as a gamepad ("gamepad added:
     Nintendo Switch Joy-Con (R)"), next to Steam's virtual pad. Not yet checked on screen:
     whether a Joy-Con button then reaches the shell twice.
- In the shell (the user, Joy-Con alone, Steam Controller off): "dead zone issues" and a
  "weird" button mapping. What the shell has open then: `Microsoft X-Box 360 pad 0` (Steam's
  virtual pad, here made for the Joy-Con) and the kernel's `Joy-Con (R)`. The kernel device
  has the stick as the *right* stick (`ABS_RX`/`ABS_RY`, flat 500) and no left one; Steam's
  SDL mapping for the same Joy-Con is `leftx:a0,lefty:a1` with its own button order, the
  layout for a Joy-Con held sideways. *Inferred, not measured:* one push of the stick
  reaches the shell as two sticks that disagree about the direction, and one button as two
  different buttons; `GamepadInput` keeps one set of stick values for all pads. The user
  also saw Home act as the Steam button (Steam's mapping has `guide:b5`) and A/B/X/Y
  "behave strangely". Changed: the shell opens only Steam's virtual pads (28de:11ff), so a
  Joy-Con works in the shell the way Steam maps it, held sideways.
- Home on the Joy-Con is Steam's button (it opens Steam's menu); the user wants it to be
  ours. Found, nothing tested: no setting that rebinds it (`controller_guide_button_focus_steam`
  in `steamui.so` is the desktop client's "Guide button focuses Steam"). `steamclient.so`
  has the strings `controller_blacklist` and `SDL_GAMECONTROLLER_IGNORE_DEVICES`, two
  possible ways to make Steam ignore a controller altogether; `config.vdf` has no
  `controller_blacklist` entry now and Steam's environment has no such variable. Steam's
  environment can be extended without root by a drop-in for the user units (see the session
  notes above). The kernel's `Joy-Con (R)` device reports Home itself (`BTN_MODE` is in its
  key bitmap), whoever else reads the controller.
- `controller_blacklist`, from Steam's community forums (no Valve documentation): a line in
  Steam's `config/config.vdf`, `"controller_blacklist" "57e/2006,57e/2007"` (hex, no
  leading zeros, commas), edited while Steam is stopped or Steam overwrites it. One report
  there says a blacklisted controller then doesn't work in games outside Steam while Steam
  runs. Untested here.
- Talking to the Joy-Con ourselves works next to the kernel driver and Steam, as `deck`,
  over `/dev/hidraw5` (plain read and write, Python): 68 input reports a second (type
  `0x30`), battery full, device info by subcommand `0x02` (firmware 4.25, "Joy-Con (R)"),
  and the player light moved to 2 and back by subcommand `0x30`, each acknowledged. Neither
  Steam nor the kernel logged anything about it. `/dev/uinput` is open to `deck` as well,
  so a program of ours can make virtual controllers.
- Direction set by the user: full control of the Joy-Cons is ours, "what a Switch would
  normally do with them", including forming two into one unit; Home on a Joy-Con brings
  up the shell; the emulator may be customised for it; perhaps shown to Steam as virtual
  devices. Their experience of Joy-Cons on Linux: a poor stack and no UX to speak of.
- What exists elsewhere today (looked up, nothing tried):
  - Steam combines two Joy-Cons itself. This Steam has the setting ("Combine Pairs of
    Nintendo Joy-Con Controllers" in Settings → Controller, "Combine Joy-Con Pairs" in the
    quick access menu), a `controller_switch_joycon_pair` layout and gyro options per
    Joy-Con. The ArchWiki says it makes `joycond` unnecessary, and that `joycond`'s udev
    rule stops Steam's own driver.
  - SDL's own Joy-Con driver (hidraw) combines a pair into one controller by default
    (`SDL_JOYSTICK_HIDAPI_COMBINE_JOY_CONS`, since SDL 3.2), has a vertical mode for a
    single one, motion and the Home light. Any SDL program that may open the hidraw node
    gets that, emulators included.
  - Ring-Con: a third-party project ported "the Ring-Con input logic used by Eden" into
    Ryujinx because the original Ryujinx has none; a yuzu-derived fork carries a
    `joycon_protocol/ringcon.cpp`. So Eden reads a real Ring-Con itself. Whether Ryubing
    does was not found.
  - `joycond` (pairs through the kernel driver's devices, shoulder buttons pressed together)
    still exists; no change this year found. Linux 7.4 has a driver for Switch 2
    controllers (USB only), from Valve; gabecube runs 7.2.7.
  - InputPlumber on gabecube ships a mapping for the Pro Controller only
    (`60-switch_pro.yaml`) and isn't running.
- **Decided by the user: "We override everything."** Their reading of the above: everyone
  does it their own way, there is no single cohesive solution, and glue between other
  people's pieces breaks with a random update. So one service of ours is the only thing
  that talks to a Joy-Con; Steam, the emulator and every other program get virtual
  controllers that the service makes. Not chosen: Steam's pair setting plus Eden's own
  Ring-Con driver; Steam's `controller_blacklist` as the way to keep Steam out (a setting
  of Steam's that Steam may change).
- The user's controllers: two pairs of Joy-Cons, a Pro Controller, the Ring-Con. Decided by
  the user for the Pro Controller (057e:2009, same protocol): for now it is handled as a
  generic controller, since its form factor isn't unusual; anything special it needs is
  done later. So it stays with Steam, and the rule and the service cover Joy-Cons only.
- How to keep everyone else out, proposed and not yet tested: a udev rule of ours takes the
  user-access tag off a Joy-Con's hidraw and input nodes and gives them to group `input`
  (which exists, and `deck` is not in it); the service runs as a system unit as `deck` with
  that one extra group. Steam and SDL programs run as `deck` without it and can't open the
  nodes. It needs root once. `/etc/systemd/system/*.service` is on SteamOS's default keep
  list; the rule needs an entry in `/etc/atomic-update.conf.d/` like the remote's. Rule order
  on this system: `70-steam-jupiter-input.rules` and `70-uaccess.rules` set the tag,
  `73-seat-late.rules` applies it, so ours sorts at 72.
- **The rule hides the Joy-Con.** Installed by the user as
  `/etc/udev/rules.d/72-tv-joycon.rules` (Joy-Cons 057e:2006 and 2007 over Bluetooth:
  `TAG-="uaccess"`, group `input`, mode 0660, for the hidraw node and the kernel driver's
  input nodes). After the next reconnect: all four nodes `root:input 660` with no ACL for
  `deck`, opening them as `deck` fails, nothing holds them, Steam's controller log has no
  line for the connection and Steam made no virtual pad, and the shell logged no gamepad.
  The kernel driver still binds and the Joy-Con stays connected. The rule is not yet on the
  update keep list.
- **And the extra group gets in.** The same Python test, run by the user as
  `systemd-run --uid=deck --gid=deck -p SupplementaryGroups=input`: 67 reports a second,
  device info, and the player light moved to 2 and back, all acknowledged. So a system
  unit with `User=deck` and `SupplementaryGroups=input` is all the service needs; being
  `deck`, it can also be restarted without root by ending its process (`Restart=always`).
- The weak link shows again with nobody but the kernel driver reading: "compensating for 7
  dropped IMU reports", `delta=135 avg_delta=14`, 70 to 100 such lines a minute around 13:00.
  The user: the Joy-Con was in another room earlier, later "a few meters" away. Measured
  after that, three windows of 40 s: 1, 2 and 1 late-packet lines, worst gap about 100 ms.
  The middle window had the switched-off Bluetooth mouse blocked, to rule out the
  background search for it; no difference. Wi-Fi is on 5 GHz and the soundbar wasn't
  connected over Bluetooth. *Inferred:* the bad numbers, the -86 dBm and probably the first
  dropped connection were distance and walls, not the machine.
- Scaffold of the service written: `controllers/`, binary `tvcontrollers`, C++ with Qt Core
  and D-Bus, the hidraw node read directly (no hidapi; my choice, offered to the user twice
  without an objection). Working: finding Joy-Cons, the protocol's reports and subcommands,
  the D-Bus interface. Outlined only: units, virtual controllers, Bluetooth. How it fits
  together is in `controllers/DEVELOPMENT.md`. Built and started in the toolchain image.
- Installed by the user (`system/install.sh`: rule, unit, keep-list entry) and running as
  `deck` with the groups `steamos-log-submitter,input,wheel,deck`. It reached the session
  bus at once, found the right Joy-Con on its next connection ("ready, firmware 4.25
  battery 4 of 4") and lists it over D-Bus as unassigned. Seen at its start: a Joy-Con
  that had gone quiet but whose node still existed gave "no reply to subcommand 2" and 3,
  then "lost: Input/output error" 14 s later; the service doesn't yet give up on a node
  that never answers. (It does now.)
- The kernel driver's writes do land on ours. Seen by the user on a reconnect: the sweep
  (the Joy-Con itself), two flashes (the service's "unassigned" pattern), then light 1
  alone: `hid_nintendo` ends its setup with "assigned player 1 led pattern", after the
  service had opened the node. Changed: the service opens a Joy-Con only once the driver's
  input devices exist (it creates them last) and one more 250 ms interval has passed.
  Restarting the service by ending its process, without root, works.
- That wait wasn't enough. The user: the lights now end either flashing or dark, with a
  hiccup in the sweep when it works. The kernel log of one reconnect: input devices at
  13:22:03.67, then `joycon_enforce_subcmd_rate: exceeded max attempts` at 04.02, 04.33 and
  04.58, so `hid_nintendo` still sends for about a second after its input devices exist,
  and the service's traffic (it opened the node at about 04.0) upsets its rate limiter.
  What it sends there, and which write leaves the lights dark, was not found out.
- **Decided: the kernel driver goes.** The user asked whether it can be masked and whether
  we need it at all. We don't: the service does everything itself. `blacklist hid_nintendo`
  plus `install hid_nintendo /bin/false` in `/etc/modprobe.d/tv-no-hid-nintendo.conf`
  (`/etc/modprobe.d` is not on the default keep list; the service's keep file adds it).
  Per device it can't be done: `hid-generic` refuses a device a loaded special driver
  claims, and an unbound device has no hidraw node. So the Pro Controller loses the driver
  too; Steam reads it through hidraw itself. Not in the initramfs; nothing else uses the
  module. Not yet installed, and the Pro Controller without the driver is untested.
- Installed by the user at 13:28:04: `rmmod` took the driver out, `hid-generic` bound the
  connected Joy-Con at once ("input,hidraw5: BLUETOOTH HID v80.01 Gamepad"), and the
  service read it there (ready at 13:28:05). `/sys/bus/hid/drivers` no longer has
  `nintendo`.
- A bug of the service's own, seen in its debug log: the lights command went out twice,
  50 µs apart ("subcommand 30 f0 try 1", "try 2"), because a reply's callback queued a
  command and both it and the reply handler sent the queue's head. Fixed.
- **The Joy-Con stopped calling the machine.** It was lost at 13:28:55 (cause not known;
  possibly switched off by the user for a reconnect test) and from then on a button press
  gives "a faint flash from the LED closest to the connect button", then dark, where
  before it gave the sweep. On the machine: no kernel or bluetoothd line, the Joy-Con still
  paired, bonded and trusted, the adapter up with page scan on (`hciconfig`: `UP RUNNING
  PSCAN`). A 45 s `btmon` trace taken by the user while pressing buttons holds no HCI
  event at all, so nothing reaches the machine: the Joy-Con doesn't page it. Why is open.
- With the Joy-Con held in sync mode (sweep), `bluetoothctl connect` from the machine
  succeeded at 13:39:45 with the pairing it had, so the keys are intact on both sides.
  The kernel line differs from a Joy-Con-initiated connection: "BLUETOOTH HID v0.01"
  against "v80.01". The service then asked for the device info three times within 750 ms
  of the node appearing, got no answer and gave up; the Joy-Con disconnected within the
  next half minute with nobody talking to it. Earlier the service only ever started a
  second or more after the node appeared (it was waiting for the kernel driver). Changed:
  the first subcommand is tried for 5 s, and a Joy-Con given up on is looked at again
  while its node exists.
- Without the kernel driver the outcomes were still "sweep ending with nothing" or four
  flashing lights, while the service's log was the same each time (device info answered on
  the second try about 0.4 s after the node, full reports on, lights `f0` acknowledged). A
  read-back was added (subcommand `0x31`, 0.4 s after setting; set again if different): it
  answered `f0` on all of four reconnects.
- **What the user was doing, and what the outcomes are** (their report after many tries):
  a short press of the sync button on a Joy-Con that is off gives a very short flash of
  the nearest light and nothing else, which is the "faint flash" above and not a fault; a
  long press gives the sweep (pairing mode) and connects only sometimes; a normal button
  connects about half the time, "sweep → nothing" or "sweep + visible hiccup + connected
  and flashing". So the dark outcome is a failed connection, not lights. In the log, three
  of four reconnects have "lost: Input/output error" and the new node 0.3 s apart: the
  machine only gave up the old connection when the new one came in. *Inferred, not
  measured:* a Joy-Con that is switched off just stops, the machine keeps the dead link
  until its timeout, and a button press in that time collides with it. Changed: 1.5 s
  without a report (they come every 15 ms) counts as gone and the service has bluez
  disconnect the Joy-Con (`org.bluez.Device1.Disconnect`).
- Home is seen by the service ("Home on Joy-Con (R)").
- That version in the user's hands, four switch-offs: each "went quiet", the disconnect
  asked for, bluetoothd's "No matching connection for device" 4 s later, and the next
  connection about 10 s after the quiet. The user: after a disconnect one has to wait a
  few seconds before a reconnect works. So the dead link is real and blocks the Joy-Con:
  about 1.5 s to notice plus about 4 s for bluez to drop a link whose other end is gone.
  Left alone, the machine kept such a link about 14 s (one measurement, 13:14:46 to
  13:15:00).
- **The user on dropping a quiet Joy-Con:** there is a reason to keep the connection up,
  interference or people taking the Joy-Cons out of range; one that went off is hard to
  tell from one that isn't reachable, "so we need some leniency". The forced disconnect is
  out again. The service now only marks a Joy-Con quiet after 1 s without a report and
  logs what could tell the two cases apart: the longest gap and the number of gaps over
  40 ms in the second before, the start of the last report, how long it was away if it
  comes back, and bluez's own connect and disconnect events with their reason. No policy
  chosen yet.
- **Switched off and out of reach look different.** One sample each, by the user:
  - Switched off with the sync button (13:58:43): "longest gap 28 ms, 0 gaps over 40 ms"
    in the second before, then nothing. bluez ended the link 20.03 s after the last report
    with `org.bluez.Reason.Timeout, Connection timeout`: the link supervision timeout is
    Bluetooth's default 20 s, and the Joy-Con says nothing when it switches off. A button
    press 7 s after that connected.
  - Carried out of reach (13:59:21): "longest gap 252 ms, 8 gaps over 40 ms" before the
    first silence, back after 1.3 s, quiet again, back after 1.2 s, then away for 14.9 s
    and back **on the same connection**, no disconnect: inside the 20 s, Bluetooth's own
    leniency works.
  - The last report carries no mark of a switch-off (byte 2, battery and connection, is
    `8e` in both).
- **Decided with the user:** an abrupt stop (no gap over 40 ms among the last 64, then 1 s
  of silence) is taken as switched off and the service has bluez disconnect the Joy-Con;
  any other silence is left to Bluetooth's 20 s. The user added that the battery level is
  known too; it is logged with the stop, so an empty battery can be told from a switch-off
  (the action is the same). Resting on one sample of each case.
- First run of the rule, user's verdict "seems fine", but the log disagrees for the
  switch-offs: two of them (14:05:27, 14:05:42) had a longest gap of 44 and 45 ms, one and
  two reports over the 40 ms limit, and were classed as a fading link and left alone. The
  link then timed out 10.4 and 10.5 s after the last report (not 20 s as at 13:59; why it
  differs is not known) and the Joy-Con, whose button was being pressed, connected 0.23 s
  after that. The walk out of reach was classed right (255 ms, 9 late) and came back four
  times, after up to 7.3 s, on the same connection. The limit for a late report is now
  100 ms; not yet tried.
- With the 100 ms limit, two switch-offs (14:08:32, 14:08:49; longest gaps 59 and 29 ms)
  were classed as abrupt. The sequence each time: quiet 1.07 s after the last report, the
  disconnect asked for, the node gone 20 ms later, bluez's "disconnected" 4.6 and 4.2 s
  after that (reason given as `org.bluez.Reason.Remote`), so the machine is free again
  about 5.7 s after the Joy-Con stopped. The user's button presses came about 10 s after
  the stop and connected within 0.6 s. A walk out of reach in the same run (883 ms, 6
  late) was left alone and came back after 2.0 s and after 16.2 s on the same connection.
  Not measured: how long a Joy-Con keeps trying when a button is pressed inside those
  5.7 s (at 14:05:36 one got in 0.23 s after the old link ended).
- Units and the virtual controller written. Chosen: the Switch's gestures (SL+SR for one
  Joy-Con sideways, L+R across a left and a right one for a pair); the virtual controller
  presents itself as an Xbox 360 pad (045e:028e, xpad's layout) so nothing needs a mapping,
  with the guide button declared but never pressed; buttons mapped by position. The right
  Joy-Con's factory stick calibration reads as centre 2023/1871, below 1352/1134, above
  1257/1038; it has no user calibration.
- First unit formed by the user (14:16:27): SL+SR gave "player 1 is Joy-Con (R) sideways"
  and the virtual controller `TV Controller 1`. Steam found it in the same second ("Local
  Device Found, type: 045e 028e, Product: Xbox 360 Controller", SDL mapping with
  `guide:b8,leftstick:b9,rightstick:b10`), opened it and made its own virtual pad; the
  shell ignored ours ("not one of Steam's") and added Steam's. So the chain Joy-Con →
  service → virtual controller → Steam → shell holds. The user: "seems OK", and it works
  in YouTube too.
- Home on a Joy-Con: the shell's `ShellService` now listens for the service's
  `HomePressed` D-Bus signal and passes it on as the remote's Home. Built; not deployed.
  (Deployed afterwards and confirmed by the user.)
- Pairing from the service, through bluez's D-Bus API: `SetDiscoveryFilter` (classic
  Bluetooth only) and `StartDiscovery`; a device named "Joy-Con…" that isn't paired gets
  `Pair`, `Trusted = true` and `Connect`. The service registers its own agent
  (`NoInputNoOutput`, not the default one) that says yes only for a device it is pairing.
  First use: the left Joy-Con (70:F0:88:04:6D:7D), held in sync mode by the user, was found
  10.7 s into the search, paired 4.4 s later and ready 0.6 s after that (firmware 4.25,
  factory calibration centre 2009/2327). All of it as `deck`, no root, no bluetoothd
  complaint. The search is started by hand for now:
  `busctl --user call local.tvcontrollers /local/tvcontrollers local.tvcontrollers StartSearch`.
- The other two Joy-Cons paired in one search (14:36): the right one 48:A5:E7:6B:35:8C
  found 1.5 s in and paired 6.2 s later, the left one 48:A5:E7:6B:1A:56 right after it in
  6.4 s. All four are now paired with gabecube.
- First pairs formed by the user with L+R: player 1 is 70:F0:88:04:6D:7D (L) with
  70:F0:88:03:DD:CE (R), player 2 is the 48:A5… two, formed three seconds after the second
  one connected. Two virtual controllers (`TV Controller 1` and `2`), and Steam made a pad
  for each (`Microsoft X-Box 360 pad 0` and `1`). The user's photo: one light on each of
  the first two, two lights on each of the others.
- The user on the pairs: A/B/X/Y "might be mapped incorrectly". They were mapped by
  position (the Joy-Con's bottom button B as the pad's bottom button, Xbox A), so B was OK
  in the shell and A was Back. Changed for a pair: by letter, Joy-Con A is the pad's A and
  so on, which swaps the positions against an Xbox pad but makes A confirm and prompts
  match the printed letters. *My reading of the report; not yet confirmed.* A sideways
  Joy-Con stays by position (bottom button OK), which the user had called OK; a Switch
  uses the right-hand button there.
- **The rule, from the user with three photos** (a right Joy-Con upright, a right one
  sideways, a left one sideways, the thumb on the right-hand button each time): "The
  mapping of buttons is all about the orientation", that button is the same one from the
  player's view and "should probably be whatever we call A". So in every grip the right
  one of the four is A, the lower B, the upper X, the left Y, which is the Switch's own
  rule. The upright pair already did that after the change above; the sideways tables are
  changed (they had the lower button as OK), which also overrides the "stays by position"
  above. The pad's buttons are now named A/B/X/Y in the code, by the letter programs see.
  The user afterwards: "This works so well. I am in a Steam game, I connected a joy con,
  and it immediately works with no issues." So a controller formed while a Steam game runs
  is picked up by the game through Steam's pad, with no setup. The game itself only
  looked at the first controller, which the user takes to be the game's limit.
- **The Pro Controller joins the service**, decided by the user after this ("at this point,
  I think we should do the pro controller too"), reversing "generic controller for now"
  above. It speaks the same protocol, so it is a `JoyCon` with side `Both`: both sticks
  and both calibrations, the full button map of a pair, and a unit of its own as soon as
  it connects. The rule now covers 057e:2009 over Bluetooth (the input rule got
  `ATTRS{id/bustype}=="0005"`, which a Joy-Con's input device shows); a Pro Controller on
  USB is left to Steam, since over USB the protocol needs a handshake the service doesn't
  do. The search pairs a device named "Pro Controller" as well. Built; the rule needs the
  user's sudo, and nothing of it is tried.
- First run with the Pro Controller (98:41:5C:39:1A:2F), after the user installed the
  wider rule: found 1.5 s into the search, paired in 5.1 s, both factory calibrations read
  (left centre 1980/1931, right 2005/2048), "ready, firmware 4.33 battery 3 of 4", and at
  once "player 1 is Pro Controller" with `TV Controller 1`. Its node is `root:input 660`
  on `hid-generic`; Steam's log has only our virtual pad ("045e 028e, Xbox 360
  Controller"), not the Pro Controller. The user: "Pro controller seems good", and the
  shell's power menu entry that turns controllers off (it disconnects Bluetooth gamepads
  through bluez) worked on these controllers too.
- A controllers screen in the shell, design agreed with the user: a Controllers entry in
  Settings; the search runs only while the screen is open (it slows the controllers in
  use); a list of controllers with player number and battery; OK offers "Change grip"
  (the service's `EndUnit`) and "Switch off". Forgetting a controller is left out of this
  version. Built and started headless; not deployed.
- Deployed, and the user on its shape: unsure what the UI should be, but a Controllers
  section holding "a choice control that has no choices, but acts as a button to open the
  real thing" is convoluted. Changed: the Controllers category shows the controllers
  directly where the other categories show their options, and the search runs while the
  focus is in that list. Also: a settings line that only opens something (the album
  picker) no longer shows the ‹ › of a value that can be stepped. Deployed; the user:
  "Yes, better". Whether "Change grip" was tried is not known.
- The user on the list: its first line was "Player 2", the second "Player 1"; the number
  could be drawn like the light pattern on the controller; and players should be
  reassignable without unbinding everything and redoing it in order. They pointed to
  Nintendo's own screens as "a lot more visual"
  (https://www.nintendo.com/sg/support/switch/controller/index.html; the page is mostly
  screenshots; its text says the order on a Switch is the order in which the controllers
  are pressed on "Change Grip/Order", and that the grip is chosen with L/R or SL/SR).
  Changed: the service lists units in player order and can make two trade numbers
  (`SwapPlayers`); the shell's line shows four lights as the controller does, and Left and
  Right trade places with the neighbour. When two units trade, their virtual controllers
  are exchanged too. *Assumed, not checked:* that Steam orders controllers by when they
  appeared, so that the first virtual controller is the game's first controller. Built;
  not deployed.
- Deployed. The user: it swaps, but the selection should follow the moving controller, the
  rate is far too high, and they had in mind "a handle you have to grab (separate
  focusable control per row)" that then moves up or down until the move is ended, with
  both confirm and cancel leaving it where it ended up, "because it is easy to mess up the
  input of a d-pad or stick and reassign players unintentionally". Causes of the first
  two: the list reset its own index to the first line on every model change and that was
  taken for a selection; and a held Left or Right repeated, each repeat a swap. Rebuilt
  that way: a line has a handle (the lights) and a body; Left goes to the handle, OK grabs
  it, Up and Down move one step per press, OK or Back lets go. Built; not deployed.
  Deployed afterwards; the user: "This is much better. Could be iterated on if this
  becomes a bigger project, but for my use, it is perfect already."
- The service also got `EndUnit(player)`: ends a controller, its Joy-Cons stay connected
  and wait again. Built, not tried.
- The user also: it "felt a bit slow when the second set of joycons was pairing", while
  the first pair was in use. *Inferred, not measured:* the search (Bluetooth inquiry)
  takes radio time from the connected Joy-Cons. Nothing changed for it; a search is short
  and only runs when asked for.
- The first connection ended after 5 s (Steam: "Controller device closed after hid_read
  failure"), with nothing in the kernel log. The Joy-Con then reconnected by itself on a
  button press and stayed for the 45 s watched. A sleeping Joy-Con can't be connected from
  the machine (`br-connection-create-socket`); it connects when a button is pressed.
- The radio link is weak where the Joy-Con was: RSSI -86 dBm when found, and the kernel
  driver logs late motion packets (`delta=89 avg_delta=14`, up to 150 ms against 14 ms).
- bluez shows `WakeAllowed: yes` for it. Not tested: whether a button press on a paired
  Joy-Con wakes the suspended machine. It connects by calling the machine (classic
  Bluetooth), unlike the remote's advertising, so it may.

## What the emulators expect from controllers (looked up 2026-11-23)

The user wants motion, the Ring-Con and the IR camera verified on our side first, with a
test screen, before any emulator is involved; stick calibration is left for much later.
Their question before designing it: what do the emulators expect? From Eden's source
(GitHub mirror `eden-emulator/mirror`, read through a fetch; files named below), nothing
run:

- **Motion:** `src/input_common/drivers/udp_client.cpp` is a client of the cemuhook (DSU)
  UDP protocol. Servers come from the setting `udp_input_servers` (`host:port`, comma
  separated); it asks each for pads 0 to 3 and subscribes to their data every 3 s. Per
  pad it takes gyro pitch, roll and yaw (multiplied by 1/312), the accelerometer, two
  touch points, sticks, 16 buttons and the battery. A controller's motion is bound with a
  string like `motion:0,pad:0,port:26760,guid:…7f000001,engine:cemuhookudp`
  (`docs/user/GyroControls.md`, a Steam Deck guide; port 26760 on localhost). Community
  notes say Eden samples motion at a fixed 200 Hz and that an irregular stream feels
  stuck. Whether it also takes SDL's sensors on Linux was not confirmed.
- **Ring-Con:** `src/yuzu/configuration/configure_ringcon.cpp` treats the ring sensor as a
  bindable analog input: any device's axis (`axis_x`, `invert_x`) or two buttons
  (`analog_from_button`), with a `deadzone` (default 0.15). The expected range isn't
  stated there. Separately it can use a real Ring-Con through its own "Direct Joycon
  driver", which needs the Joy-Con itself and so isn't for us.
  `src/input_common/helpers/joycon_protocol/ringcon.cpp` gives that driver's steps, as
  facts for our own: full 60 Hz reports; MCU on; MCU mode standby; "get external device
  info" repeated until the device is the Ring-Con (up to 42 tries); "set external format
  config" with a fixed 37-byte block; "enable external polling" with `04 01 01 02`. Where
  the flex value sits in the report is in a file not read yet.
- **IR camera:** `configure_camera.cpp` and `src/input_common/drivers/camera.cpp`: Eden
  takes IR images from a PC camera through Qt Multimedia (the device id is the setting
  `ir_sensor_device`), resampled to 320x240, 160x120, 80x60, 40x30 or 20x15 at one byte a
  pixel, handed in through `SetCameraData(width, height, pixels)`. No path for a real
  Joy-Con camera in those two files.
- **Ryujinx:** not looked up today. From memory, not checked: motion through cemuhook as
  well, no Ring-Con (a third-party port adds Eden's), no IR camera.

What follows for the service: motion can go out as a cemuhook server, a standard several
emulators read, with no patch; the ring's flex as an ordinary axis of a virtual device,
bound in Eden's ring settings, with no patch; the IR camera needs either a camera device
Eden can open or a small patch at `SetCameraData`.

Agreed with the user on that basis: motion first, then the Ring-Con, then the IR camera
as a bonus (they rarely use it; their side thought: IR lights in the room to help
positioning); a 3D view on the test screen; the Ring-Con and the leg strap are at hand.

- Motion built into the service (2026-11-23): calibration read, sensor on, three readings
  a report converted to g and degrees a second, and served by a cemuhook server on
  localhost:26760 with each Joy-Con as its own pad. First run, the Pro Controller lying
  still, read by a small test client for 6 s: 1200 packets, 200 a second, gap median
  5.2 ms, 95 % under 5.7 ms, longest 20.3 ms, no bad checksum; acceleration
  (-0.03, +1.00, +0.20) g, length 1.02; rotation (-0.2, -0.1, -0.3) degrees a second. Its
  factory calibration: accelerometer origin 26/204/197, sensitivity 16384; gyroscope
  origin -10/5/2, sensitivity 15335.
- gabecube had gone to sleep before the deploy (unreachable, then "resumed" at 17:08:03).
  The kernel log at the resume has Bluetooth connection lines and the Pro Controller was
  connected at once; whether it was what woke the machine isn't established.
- The motion test screen written in the shell: a "Motion test" action on a controller in
  Settings → Controllers, a client of the service's cemuhook server, with a 3D shape per
  Joy-Con (Qt Quick 3D) and the readings. The toolchain image got `qt6-quick3d` 6.11.1-1,
  the version on gabecube, as one layer on the existing image (`verify.sh`: 360 shared
  packages equal; gabecube now reports SteamOS 3.9.6, build 20261112.101). Which way the
  model turns depends on the axis mapping, which is a guess until seen. Built; not
  deployed.
- **The controllers wake the machine.** The user, asked what woke it at 17:08: "Both the
  joycons and the pro controller can wake it". So a button on a paired Joy-Con or Pro
  Controller brings gabecube out of sleep, which the remote can't do (its Bluetooth is
  low energy and advertises all the time; these are classic Bluetooth and call the
  machine). bluez had them as `WakeAllowed: yes` from pairing; nothing was set up for
  it.
- The motion test on the TV, the user: "Yep. Seems to be right" (the shape follows the
  controller, so the axis mapping holds as far as the eye can tell; they tried the right
  Joy-Cons, whose sensor is mounted the other way round and turned in software, and the
  Pro Controller; the left ones not yet), and
  "It's hard to judge the pull": the acceleration was three numbers. Added: the push
  (acceleration with gravity taken out, in the room's frame) as an arrow from the shape
  and as a bar from 0 to 4 g with a mark at the strongest lately. Deployed.
- The user on that: the arrow is drawn inside the Pro Controller's shape and mostly
  hidden; and "I was just trying two joycons and they suddenly disconnected". From the
  logs:
  - A bug of mine in the dialog: `ChoiceDialog` closes first and reports the choice
    after, and the pane remembered "Motion test" in the choice handler to act on it in the
    close handler. So the test opened one dialog late: nothing on choosing it, then on the
    next dialog's close, whatever was chosen there. At 17:28:47.99 the dialog on the Pro
    Controller's line was closed with "Switch off" (a stick push down, then A, in the
    shell's log): the Pro Controller was disconnected as asked, and the stale request
    opened the pair's motion test at the same moment.
  - The left Joy-Con 48:A5:E7:6B:1A:56 then dropped by itself at 17:29:07.27: bluez's
    reason `org.bluez.Reason.Unknown, Unspecified`, its last report 196 ms earlier, no
    request from the service and no key in the shell for 19 s before. Cause not known. Its
    pair ended with it, as designed, and the right Joy-Con went back to waiting, still
    connected; to the user that is both gone.
  - "cannot search: Operation already in progress" several times: a search asked for
    right after a stop, while bluez was still ending the last one.
  Changed: the test opens straight from the choice; the arrow starts outside the shape and
  the camera stands further back; a refused search start is tried again for 3 s. The user
  also saw the test always open for the same set of controllers whatever line was chosen:
  the same late request, which carried the unit of the choice before. Deployed.
- The user's design for showing movement, in place of the arrow: "Let the controller move
  in a bounding box and move the center of the bounding box to the position of the
  controller. The bounding box doesn't move relative to the screen. You just see the
  motion of the controller represented on screen." Built that way: a wire box fixed in
  the view; the shape's place inside it is the push (gravity removed, room's axes) added
  up twice and held by a critically damped spring back to the middle (4 rad/s), limited
  to 0.3 m each way. An accelerometer alone can't give a place, only movement: the spring
  keeps what a hand does within about a second and drops the drift. The arrow is gone;
  the push bar stays. Deployed. The user: "The easing is too aggressive I think. It's fine
  if they bump into the edges of the bounding box." Changed: the spring from 4 to
  1.2 rad/s, and, so that a push that doesn't go away can't park the shape at a wall,
  the push's own 1.5 s average is taken out before adding up. Deployed. The user allowed
  further tuning of this screen to be deployed without asking each time ("no need to ask
  for now").
- The user on the result: it shows the force as movement; moved quickly from one point to
  another, "the force affects its speed and its speed over time affects its position",
  but on screen the shape "kinda snaps back" when the controller stops. Cause: the spring
  was critically damped, so it also braked the speed all the time (2.4 a second); the
  speed was gone before the hand slowed down, and the slowing-down then drove the shape
  backwards. Rebuilt as they describe: push → speed → place, with the speed fading only
  slowly (3 s). What keeps it from running away is stillness: when the controller turns
  under 12°/s and its push hasn't changed by 0.06 g for 0.12 s, the speed is set to zero
  and the push still measured is learned as error and taken out from then on. The shape
  drifts back to the middle over about 6 s (the box following the controller). Deployed.
  The user: "Let's just turn off the easing altogether. The recenter button should be
  fine." Done: no drift back to the middle and no fading of the speed; the shape stays
  where a movement left it, up to the walls, and OK puts it back. The correction at
  stillness stays, since it doesn't move the shape, only stops it. Deployed.
- The user's test that found the real fault: moved quickly up by about a metre, the shape
  starts up, "but then moves back down when I stop moving it. The stopping force makes it
  travel backwards instead of stop." The box is 0.3 m each way; the shape reached the wall
  early in the move and the code set its speed to zero there, so the hand's slowing down
  was taken off zero and became travel the other way. The earlier "snap back" was at
  least partly this too, not only the spring. Changed: at a wall only the place is held,
  the speed is kept. Stillness must now last 0.25 s (was 0.12 s), so that the calm middle
  of a long smooth move is less likely to be taken for rest. Deployed.
- The user, after asking to see the code: in a 1 g world, a controller at rest that shows
  1 g on one axis and something on another doesn't add up; what does the Switch do for
  games, or does each calibrate; how does the measured force relate to orientation; and
  the stillness test is most likely upsetting slow movements. Measured at rest, all three
  lying on the table (4 s each, 200 readings a second):

  | Controller | Protocol x, y, z (g) | Length | Factory accelerometer origin (x, y, z) |
  |---|---|---|---|
  | Joy-Con (L) 48:A5…1A:56 | +0.01, +1.07, -0.07 | 1.07 | -140, -29, 770 |
  | Joy-Con (R) 48:A5…35:8C | -0.02, +1.03, -0.06 | 1.03 | 105, -42, 526 |
  | Pro Controller | -0.01, +1.00, +0.19 | 1.02 | 26, 204, 197 |

  (sensitivity 16384 on every axis; gyroscope sensitivity 15335; rotation at rest within
  0.3°/s.) So the strength at rest is up to 7 % over 1 g, most where the z origin is
  largest; with the origin left out of the divisor (reading / 4096) the same readings
  would be 1.02, 1.00 and about 1.01. The Pro Controller's 0.19 on z is tilt: it doesn't
  lie flat.
- How others convert, read from their source (Eden's `joycon_protocol` and the kernel's
  `hid-nintendo.c`): both leave the accelerometer's origin out of the reading and put it
  in the divisor, g = reading × 4 / (sensitivity − origin), as the service does; both
  subtract the gyroscope's origin. They differ on the gyroscope's scale: Eden uses
  936 / (sensitivity − origin) degrees a second per count (0.0610 at 15335; then divides
  by 360), the kernel a fixed 14.247 counts per degree a second (0.0702; its comment cites
  a 15 % STMicro correction). The service has Eden's. Eden uses one of a report's three
  readings, the kernel all three, 5 ms apart. The kernel turns only the right Joy-Con's y
  and z, as the service does.
- Changed in the test screen (shell only): the stillness test is gone, so the place is
  purely push → speed → place; recentring with the controller lying still now also takes
  the accelerometer's reading as 1 g and the gyroscope's as zero for that controller; two
  checks are shown: "Strength" (should be 1 g at rest) and "Turned" (degrees about the
  vertical since recentring; a full turn flat on the table should read 360, which would
  settle whose gyroscope scale is right). Deployed.
- The user: errors add up quickly; the Pro Controller at rest drifts on screen, "every
  time I reset it with A, it seems to drift in a different direction". *Inferred:*
  recentring took one reading for level and for 1 g; its noise sets the level a fraction
  of a degree off in a random direction, that much gravity counts as a sideways push
  until the tilt correction has caught up (about half a second), and the speed gained
  meanwhile is kept for good, since nothing brakes it any more. Changed: recentring uses
  the sensors' average over about half a second. Deployed. A constant drift from the
  remaining error is expected all the same; that is what position from this sensor is.
- The user: the drift is very small when recentring with the remote (so pressing A on the
  controller itself shook it); "It seems it just isn't meant to be precise at all. You
  couldn't use it for VR tracking". **Decided by them:** forget tracking position and
  speed; show the acceleration as displacement inside the cube; and have a motion
  calibration like the Switch's: catch the worst drift by recording what a controller
  reports at rest on a table, per controller, and use that to correct what is reported to
  games. Controllers are told apart by Bluetooth address.
- Built that way. Service: `CalibrateMotion(address)` measures two seconds at rest,
  refuses if it moved, and stores the strength at rest and the gyroscope's reading in
  `~/.config/tvcontrollers/motion.ini`; every reading is corrected by them before it goes
  anywhere. Shell: the shape's place in the box is the push times 0.15 m a g; the test
  screen has Recenter and Calibrate, each acting 0.9 s after the press. First run, on the
  Pro Controller lying still: "at rest it showed 1.01882 g and turned 0.356388 degrees a
  second"; read back through the motion server afterwards: length 1.00 g, rotation
  0.0/0.0/0.0. Deployed. Still open: whose gyroscope scale is right (the full-turn check
  has not been done).
- The full-turn check, by the user: both Joy-Cons turned 360° on the table, and "Turned"
  was off and different every time; they asked whether precision is lost, the value being
  shown as a whole number. It was rounded only for showing. The fault was in the time
  between readings:
  - The server stamped each packet with the time it was sent, in whole milliseconds, and
    sent a report's second and third reading by a timer each. Two packets in the same
    millisecond had equal stamps, which the test screen took as "no time known" and
    counted as 5 ms: time added that never passed, by an amount that depended on the
    radio's jitter.
  - Measured after stamping readings with their own time: of 3998 steps, 3021 exactly
    5 ms, but the shortest -25 ms and the longest +15 ms. The timers delivered readings
    out of order whenever several reports arrived at once.
  Changed: `JoyCon` gives every reading its own time, 5 ms after the one before across
  reports (the arrival is only used to notice lost reports, a jump over 30 ms, and to
  nudge the clock by 1 % of its gap to ours); the server sends that time and sends the
  readings from a queue, one every 5 ms in order, two at a time when behind. Measured
  then, 20 s on the Pro Controller: every step between 4.989 and 5.158 ms, none out of
  order, 19.987 s of readings in 19.996 s. "Turned" shows one decimal. Deployed; the
  full turn not yet repeated.
- The user with a jig (two Joy-Cons either side of a remote on a mat, as a fixed starting
  point): the scale seems correct, so the 936/(sensitivity − origin) figure stays; the
  result depends on how fast they are turned; and at rest they slowly accumulate rotation
  although calibrated (48:A5…1A:56 at 1.0717 g, 48:A5…35:8C at 1.0319 g, the Pro at
  1.0187 g, gyroscope errors of about 0.2°/s each, all from 18:53–18:54). After turning
  them: it could be missed readings indeed.
- Lost reports weren't accounted for: the clock above only jumped on a gap over 30 ms, and
  one lost report is 15 ms; it also jumped backwards on arrival jitter (steps of -25 to
  -39 ms and +35 to +110 ms seen with three controllers connected). The report's second
  byte is a timer of the controller's own. Measured over 2000 reports each: Pro Controller
  3: 1997, 6: 2; Joy-Con (L) 2: 13, 3: 1979, 4: 2, 5: 3, 6: 2; Joy-Con (R) 2: 14, 3: 1975,
  4: 2, 5: 3, 6: 4, 13: 1. So it counts one per reading (5 ms), three per report, and 6
  means one report lost. Changed: a report's readings follow the last ones by 5 ms plus
  15 ms for every report the timer says is missing (our own clock only for silences over
  a second, since the timer wraps at 1.28 s); the count of lost reports is logged when a
  controller leaves. Measured then, 25 s on the Pro Controller: 5000 of 5000 steps exactly
  5 ms, 25.000 s of readings in 25.001 s. The test screen counts missed readings
  ("Missed") from steps longer than 5 ms. Deployed.
- The user with the counter: "The right joycon is missing a lot of measurements. And it's
  the one that ends up more wrong." So the turn error follows the lost readings. Measured
  right after, all three lying untouched for 30 s: 6000 readings each (Pro Controller,
  Joy-Con (L) 48:A5…1A:56, Joy-Con (R) 48:A5…35:8C) and none lost. *Inferred:* the losses
  come with handling: the hand around the Joy-Con, or its turning relative to the machine,
  weakens the link. At the time: the three controllers and the remote connected, the
  soundbar not; Wi-Fi on 5180 MHz at -40 dBm; the Steam Controller's puck plugged in.
  Why the right one more than the left is not known.
- The user: "I'm not even touching it and the number goes up every once in a while." A
  second 30 s run again lost nothing, but 150 s did: Pro Controller 30001 readings, none
  lost; Joy-Con (L) 29472 readings, 528 lost (1.76 %) in 138 gaps; Joy-Con (R) 29958
  readings, 33 lost (0.11 %) in 10 gaps; never more than two reports in a row. So the
  Joy-Cons lose reports in spells even lying still, the Pro Controller doesn't, and which
  Joy-Con is worse changes. No search was running (`Discovering: no`). The machine leads
  all three links (`hcitool con`: `lm CENTRAL`), so it isn't a scatternet; link policy
  `RSWITCH HOLD SNIFF`. *Inferred:* the Joy-Cons' own weak radio in this spot; nothing
  found in software that causes it.
- The user moved the jig to the floor, "much closer to the machine". 150 s from 19:28:05:
  Pro Controller none lost, Joy-Con (L) none, Joy-Con (R) 459 lost (1.53 %) in 151 gaps.
  90 s from 19:31:08: none lost on any. So it isn't distance: it comes in spells of
  minutes, about one lost report a second, on one Joy-Con at a time (the left one at
  19:24–19:27 on the table, the right one at 19:28–19:30 on the floor), and never on the
  Pro Controller. No search ran in that time and the shell's test screen was closed
  (the only motion clients in the service's log were the measurements). That regularity
  doesn't look like a weak signal; cause not known.
- Correction, from the user: during those runs they were "alternating between them and
  turning them". So the Joy-Con losing reports was the one in the hand being turned, the
  one lying still lost none, and about one lost report a second is about one per turn.
  That is consistent with the first reading after all: the link fades at some angle of
  the Joy-Con (its antenna, the hand around it), once a turn. It also means the "at rest"
  figures of the 150 s runs above were not at rest. The Pro Controller, lying still
  throughout, says nothing either way. The user also notes the Steam Controller's puck is
  built into the machine (the USB device 28de:1305), a possible source of interference on
  2.4 GHz; not tested.
- A seven-minute watch in ten-second steps while the user handled the Joy-Cons in turn:
  mostly nothing lost, then windows with 249 and 324 readings lost of 2000 (12 % and
  16 %) on the one in the hand; the Pro Controller none.
- The user asked whether "bridging" meant filling in the missing reports by
  interpolation. It didn't: the next readings only got a later time. Now it does: when
  the report after a gap arrives, the missing readings are filled in on a straight line
  between the last reading before and the first after, and sent in order, for gaps up to
  8 reports (120 ms). The count of lost reports goes out with `Describe` and the test
  screen shows it ("Lost reports", since recentring).
- The gyroscope's creep. Noise lying still, in 1 s windows (30 s each): the spread of the
  worst gyroscope axis 0.18 to 0.31°/s on all three controllers, the acceleration's
  strength 0.002 to 0.003 g; the gyroscope's mean up to 0.03°/s on two and 0.08 to
  0.09°/s on the right Joy-Con, 40 minutes after its calibration. Built in the service:
  after a full second in which no gyroscope axis varied by more than 0.6°/s, the strength
  by no more than 0.01 g and the mean stayed under 1°/s, the correction moves a fifth of
  the way towards what the gyroscope shows. Not while held (a hand shakes far more), and
  switched off during a calibration. It swallows a turn slower than 1°/s made by
  something steadier than a hand. After the deploy, Pro Controller at rest: mean 0.00 to
  0.01°/s. Not yet seen on a Joy-Con (none was connected), and the fill-in not yet seen
  with a real gap.
- The user, with the Joy-Cons at rest after that: "a tiny amount of jitter, but it seems
  good. Fine for an exercise game, not usable for hitting targets on the moon with
  lasers." On lost reports: interpolation for now, and a pin in it: there are probably
  better ways someone has patented or written up, worth some research or some prediction
  of the missing readings later; minor, but interesting.

## The Ring-Con (2026-11-23)

Read by the controller service through a right Joy-Con, shown in the shell's motion test.
The sequence is Eden's (`joycon_protocol/ringcon.cpp`, `common_protocol.cpp`,
`joycon_types.h`), tried on the Joy-Con (R) with firmware 4.25:

- Subcommand `0x22 01` switches the Joy-Con's second processor on (the one that also
  drives the IR camera and NFC); `0x21` with a 38-byte block (`21 01 01`, zeros, and a
  CRC-8 with polynomial 7 over bytes 1 to 36 in the last byte) puts it in standby. `0x59`
  then asks what is on the rail: the answer's first two bytes were `2000` (the Ring-Con)
  on the first ask, a second after the two commands; no waiting for the processor was
  needed. `0x5c` with Eden's fixed 37-byte block and `0x5a 04 01 01 02` start the polling.
  It worked on the first try.
- Where the value is. Eden reads the flex as a signed 16-bit value at byte 39 of the
  full report, which is inside the third motion reading (bytes 37 to 48). Measured: while
  the rail is polled, that reading's accelerometer half is not the accelerometer's:
  `00 00`, the flex, `00 20` (the ring's id), then the gyroscope's three values as usual
  (they match the second reading's). The first two readings are untouched. In the motion
  test this showed as the Push value "going crazy" (the user), since one accelerometer
  reading in three was nonsense. Fixed in the service: a third reading with that pattern
  takes its accelerometer from the second. The user: "Push is good now".
- Taking the Joy-Con off the ring: the same six bytes are all zeros from then on (polling
  stays on), and `0x59` answers `fe`. Slid back on: two asks went unanswered (about
  2 s), then `2000` again; the service sends the format block and the polling command
  again (whether that is needed a second time wasn't tried). The first version noticed
  the removal by a second of zero flex; it now goes by the id missing for ten reports
  (150 ms).
- The values, 207 s recorded while the user squeezed and pulled (66.7 readings a second,
  one per report): at rest about 3700, lowest 1474, highest 6217. At rest it varies by
  about 5 counts within two seconds, but the resting value itself moved between sittings:
  3750 held in the hand, 3637 and 3704 lying still. Which way is the squeeze wasn't
  asked; the first six excursions were all upwards and the user began with squeezes, so
  probably up.
- Decided by the user: "The game has its own calibration for the ring con squeeze. It
  needs to account for different people's arm strength, and what we show seems good. I
  would just pass raw values for squeeze on." So the service scales nothing and keeps no
  zero point; what goes to an emulator later is the raw value.
- The second processor costs battery (how much wasn't measured), so the service reads a
  ring only while it is asked to: `WatchRing(address, true)` holds for five seconds, and
  the motion test repeats it every second while it is open. A Ring Fit unit will need it
  for as long as it exists.
- The leg strap needs nothing: it holds a left Joy-Con, whose motion is already served.

## Eden for Ring Fit (2026-11-23)

After the Ring-Con worked on our side, the user chose the emulator next ("Emulator
next"), ahead of the IR camera.

What is there:

- gabecube, `~/Games/Emulators/Switch/`: `ringfit/ROM.xci` (3.3 GB, with the card's
  certificate and id files), `keys/22.5.0/prod.keys` and `title.keys`,
  `firmware/Firmware.22.5.0.zip` (325 MB), `sdcard/Nintendo` (43 GB: contents, saves,
  album). 86 GB free on `/home`. Graphics: RADV on "AMD Steam Machine (NAVI33)", Vulkan
  1.4.350, Mesa 26.2.0-devel. The processor ("AMD Custom CPU 1772") has AVX-512.
- Eden: the latest release is v0.2.1 (2026-06-01), published on its own site
  (`git.eden-emu.dev/eden-emu/eden`, files on `stable.eden-emu.dev`); the GitHub
  `eden-emulator/Releases` repository answers 451, "Repository access blocked". Linux
  builds are AppImages only (about 68 MB; amd64, legacy, Steam Deck and Zen 4 variants,
  each plain or profile-optimised). The source mirror on GitHub (`eden-emulator/mirror`)
  is readable.

What Eden's source says about input (v0.2.1 and the mirror's master, read, not run):

- Its cemuhook client (`src/input_common/drivers/udp_client.cpp`) offers buttons and
  sticks for binding as well as motion: 22 buttons, four stick axes (0 to 3: left x, y,
  right x, y) scaled `(byte - 127) / 127`, so 8 bits. The protocol's analog trigger
  fields aren't used. A pad is `pad` 0 to 3 of a server, its guid made from the server's
  address only, the port a separate parameter. It is off by default
  (`enable_udp_controller`); the server list is `udp_input_servers`, default
  `127.0.0.1:26760`.
- The ring: the binding is the setting `ringcon_analogs`, any engine's stick axis
  (`configure_ringcon.cpp` accepts every input source), with `invert_x` and `deadzone`
  (0.15 by default in the dialog). The emulated ring
  (`src/core/hle/service/hid/hidbus/ringcon.cpp` and `.h`) is always player 1's, and
  turns the axis into the sensor value as `force * 2500 + 2280`: rest 2280, range 2500
  either way. It tells the game a factory calibration of its own (`os_max` 4900, `hk_max`
  -340, zero between 2160 and 2400) and a user calibration (2500, -2500, 2280) that the
  game can overwrite (`SaveCalData`). So Eden's ring isn't our ring's raw value: ours
  rests at about 3700 and reaches 1474 and 6217 (-2230 and +2520 from rest, the same
  span). `os_max` is the high end, which fits squeezing being upwards on ours.
- Command line (`docs/user/CommandLine.md`): `-f` fullscreen, `-g <file>` the game,
  `-c <file>` another configuration file. With a folder named `user` next to the program
  everything Eden keeps (settings, keys, system files, saves) stays in there
  (`src/common/fs/path_util.cpp`). Its window class is `eden`.

Decided with the user, from three questions:

- **Eden is built from source**, not unpacked from the AppImage: "I assume we will want
  to do some small adjustments on top of it anyway, so let's set up for patching". So
  `apps/eden`, built like Jellyfin Desktop: a pinned version, our patches on top, a plain
  folder for `~/apps/eden`.
- **The shell starts it and shows its window**, like Jellyfin; no Steam shortcut.
- **The ring goes to Eden in full precision through a patch**, not as an 8-bit cemuhook
  stick axis.

The build (`apps/eden`), first findings:

- The toolchain image has what Eden asks for: GCC 16.1.1 (it wants 16), CMake 4.4, Qt
  6.11.1, SDL3 3.4.12, ffmpeg, Vulkan headers 1.4.350 from SteamOS's repositories. Added
  to the build image from those repositories: git, patchelf, zip, unzip, boost, enet,
  libzip, fmt, nlohmann-json, vulkan-headers, vulkan-utility-libraries, spirv-headers,
  qt6-charts. Eden's own build fetched the rest as source while configuring (xbyak,
  unordered_dense, httplib, frozen, SimpleIni, cubeb, sirit, VulkanMemoryAllocator, the
  time zone data, gamemode, QuaZip), into `build/src/.cache/cpm`.
- gabecube lacks enet, fmt, qt6-charts and QuaZip; it has boost-libs, libzip, libusb,
  opus, lz4, zstd, SDL3, ffmpeg, Qt Multimedia and OpenSSL in the versions built against.
- v0.2.1 doesn't compile against the repositories' fmt 12.2.0: `std::strncmp` without
  `<cstring>` in `src/common/dynamic_library.cpp`, and `fmt::format` unknown in
  `src/common/settings_setting.h` (60 files). Eden pins fmt 12.1.0; with its own copy
  built in (`-Dfmt_FORCE_BUNDLED=ON`) all 1304 steps build, no patch needed. Built for
  `znver4`, without tests, multiplayer room, web service, update check and the SDL
  frontend, with Qt Multimedia (Eden's camera input). The folder is 43 MB: the binary and
  the libraries of enet and qt6-charts. In the plain toolchain image all 207 libraries it
  names are found. Not yet run, not yet on gabecube.

### First run on gabecube (2026-11-23, evening)

The user agreed to a first run without any patch, and chose the driver design: "our own
driver sounds right" (an input driver of ours inside Eden that talks to the controller
service, in place of SDL, cemuhook and separate routes for ring, rumble and camera).

- Deployed to `~/apps/eden` (v0.2.1, all libraries found). Keys copied to `user/keys/`,
  the firmware's 238 files unpacked into `user/nand/system/Contents/registered/`.
- **The `user` folder is looked for in the current directory on Linux, not next to the
  program** (`path_util.cpp`; the handbook's "portable" tip is about Windows). Started
  from elsewhere, Eden made `~/.local/share/eden`, `~/.config/eden` and `~/.cache/eden`,
  found no keys and asked "Decryption keys are missing. Install them now?". Those three
  folders were removed again; started with `~/apps/eden` as working directory it uses
  `user/` for everything.
- Started by hand as a transient user unit (`systemd-run --user`, gamescope's environment
  file, `QT_QPA_PLATFORM=xcb`, `eden -f -g …/ringfit/ROM.xci`), its windows tagged
  `STEAM_GAME=0x7D000001` and that id put first in `GAMESCOPECTRL_BASELAYER_APPID`. The
  id is deliberately not one of the shell's: the shell takes it for a Steam game and
  leaves the screen alone. Side effect, seen by the user: the shell's power dialog came
  up "but the focus was on the screen behind it", because the shell doesn't know this
  window as its app. It goes away once Eden is a managed app of the shell.
- **Ring Fit Adventure 1.0.0 boots**: the window title names it, with RADV; the Suit-Up
  Guide video and the title logo were on screen (3840x2160 screenshots).
- Eden creates nine top-level windows of class `eden` (two at 3840x2160 besides the main
  one, bars, 100x30 stubs); the shell's "largest window of that class" needs a look.
- Stopping the unit with SIGTERM while a game runs hung until my command's 90 s limit;
  SIGKILL ends it at once. The service unit needs its own stop.
- Eden's own Joy-Con driver is on by default and tries every five seconds to open the
  Joy-Cons: "Yuzu can't gain access to this device: ID 057E:2006" and `2007`. The udev
  rule keeps it out. To be switched off in the settings (`enable_joycon_driver`).
- Eden's cemuhook client is always running and connects to 127.0.0.1:26760 by default,
  so it found our server unasked ("a program at 127.0.0.1:… reads motion"). It dropped
  our first packet as "stale": it expects the packet counter to differ from its initial
  0, and ours starts at 0. Harmless (one packet); the counter should start at 1.
- By default player 1 is a Pro Controller on the keyboard. SDL (asked through a small
  script, HIDAPI off) sees our virtual controllers as two "Xbox 360 Controller" gamepads
  whose GUIDs differ in the name's checksum: `030065335e0400008e02000010010000` is "TV
  Controller 1", `030025325e0400008e02000010010000` "TV Controller 2". So an SDL binding
  in Eden follows the player number of the moment, one more reason for the own driver.
  Steam's virtual pads were not in that list.
- A temporary binding for the first try (a script, not kept in the repository; the
  settings before it are in `/tmp/qt-config.first.ini` on gabecube): player 1 as two
  Joy-Cons, buttons, sticks and d-pad from "TV Controller 2" through SDL by raw index (A 0,
  B 1, X 2, Y 3, L 4, R 5, minus 6, plus 7, stick buttons 9 and 10, ZL and ZR as axes 2
  and 5, hat 0, sticks 0/1 and 3/4), motion from cemuhook pads 2 and 3, and the ring from
  the right stick's x axis. The key for the ring in `qt-config.ini` is `ring_controller`
  (the setting inside Eden is called `ringcon_analogs`); a key only counts when its
  `…\default` line says `false`.
- Around the first start the user saw "the joycons were going crazy for a bit". The
  service's log for that time: the machine had just woken, the pair was formed at
  20:50:17, a search ran from 20:50:33 to 20:50:35, and at 20:50:41 the right Joy-Con
  dropped (bluez: reason Unknown; 89 reports lost on the radio before, last report 214 ms
  earlier), came back at 20:50:57 and the pair was formed again at 20:51:11. What exactly
  they saw (lights, rumble) wasn't asked yet; Eden can't have sent the Joy-Cons anything.

### The motion server's directions were wrong for Eden (2026-11-23, late)

- With the temporary binding the game got to its Attachment Guide ("Insert the Joy-Con
  (L) into the leg strap pocket", "Wrap the leg strap around your left thigh … and stand
  still") and stayed there. The user: "It needs the motion data to continue from this
  screen. And the joycons are on player 2" (the Pro Controller was player 1; the binding
  was made for player 2's virtual controller and motion pads 2 and 3).
- Eden's log shows the game asking for the ring on player 1's right rail (polling mode 4
  on the right Joy-Con, `EnableJoyPollingReceiveMode`) and also opening the left rail.
- The cause, from Eden's source, not from trying: what its cemuhook client makes of a
  packet (`udp_client.cpp`, `OnPadData`: acceleration `(x, -z, y)`, rotation `(pitch,
  roll, -yaw)` times 1/312) against what its own Joy-Con driver gives
  (`joycon_protocol/poller.cpp`). That driver swaps the sensor's first two axes and then
  flips signs per side; written in the service's axes (x to the controller's top, y to
  its left, z out of its face, the right Joy-Con already turned) it comes to the same for
  left, right and Pro: acceleration `(y, -x, -z)`, rotation `(-y, x, z)`. The server's
  mapping, a guess until now, gave Eden the acceleration with all three signs reversed
  and roll and yaw reversed; only pitch was right. To the game the Joy-Con was upside
  down.
- Changed: the server now sends acceleration `(y, -z, x)` and pitch, yaw, roll as
  `(-y, -z, x)` of ours, so a controller lying face up shows -1 g on the protocol's y;
  the packet counter starts at 1. The shell's motion client turns the packets back into
  its own axes, so the motion test is unchanged. Built, not deployed: the deploy needs
  the user's go-ahead. Not yet confirmed in the game.
- Eden's 1/312 on the rotation means it takes the protocol's degrees a second as 15 %
  more than a turn per 360; our own driver will hand it the unit it wants.

- Deployed with the user's go-ahead (21:00:42). The Pro Controller lying still then read
  (0.00, -0.98, -0.19) g on the protocol's axes, as intended. The game stayed at the leg
  strap screen all the same ("It is stuck").
- Why, this time: the two Joy-Cons' motion was nonsense, (0, -9.90, 0) g and
  (0, -61.97, 0) g. At the restart both were already connected and answered slowly, and
  the service's log has for both "factory motion calibration: accelerometer origin -1 -1
  -1 sensitivity -1 -1 255 gyroscope origin 0 0 0 sensitivity 0 0 0", next to "answered a
  subcommand that isn't ours" lines. A memory read (subcommand `0x10`) was answered after
  its 250 ms were over and the next read had gone out, and the late answer, for the
  user's stick calibration (all `ff`), was taken as the motion calibration's: answers
  were matched by subcommand only. At the connects before that (20:50) the calibration
  had been read right, so the first failed attempt was the directions and this one the
  calibration. Fixed: a memory read's answer must repeat the address and length that
  were asked for. Built, not deployed yet.

- The user agreed to deploys as needed while Ring Fit is being got going ("Yes, let's
  keep going"). Deployed 21:04:42: both Joy-Cons' calibrations read right, the late
  answers now logged as not ours and ignored. With the pair formed, the left Joy-Con
  worn in the strap read (-0.18, -0.17, +0.88) g on the protocol's axes (its top up),
  the right one lying face up (0.03, -1.00, 0.02).
- The game still waited. Third cause, in Eden's log and source: **Ring Fit takes player
  1's pair apart.** It calls `SetNpadJoyAssignmentModeSingle` for npad 0 with the right
  Joy-Con as the one to keep, and Eden (`hid_core/resources/npad/npad.cpp`,
  `NPad::SetNpadMode`) then makes player 1 a right Joy-Con alone and gives the left one
  to the first player that isn't connected, as a dual controller with only its left half.
  The game then opens the left rail of that second npad (`GetBusHandle npad_id=1
  bus_type=0`). Eden's player 2 had no bindings, so the leg's Joy-Con didn't exist for
  the game. With player 2 given the same bindings as player 1 (and left unconnected), the
  game went past the leg strap to "Press in on the Ring-Con." So the motion directions
  hold for the game's leg check, and our own driver has to serve the left Joy-Con to
  whichever player Eden moves it to.

### Decided: replace Eden's controller input (2026-11-23, night)

- The stand-in for the ring (the right stick bound as Eden's ring axis) did nothing at
  "Press in on the Ring-Con." Why wasn't looked into: the user's call was "I say we clean
  up whatever they are doing with input and replace it". Eden was stopped and the screen
  given back to the shell.
- What Eden's controller input is, from its source: `hid_core`'s `EmulatedController`
  (one per player) is built entirely from binding strings in the settings
  (`ReloadFromSettings`, `LoadDevices`): one string per button, stick and motion sensor,
  each naming an input driver ("engine") of `input_common` and a device by GUID, port and
  pad; battery, colour, camera, ring, rumble and lights are derived from the strings of A
  and d-pad right. Type and "connected" also come from the settings. Drivers are
  registered in `input_common/main.cpp` (keyboard, mouse, touch, GameCube adapter,
  cemuhook, TAS, camera, virtual amiibo, virtual gamepad, SDL, Joy-Con). A driver is an
  `InputEngine`: it reports buttons, axes, motion, battery, colour and camera frames per
  device, and takes rumble, lights, the polling mode (ring, IR, NFC) and the camera
  format. Eden's own Joy-Con driver delivers a real ring as axis 100 of its device.
- The design put to the user (the contract is `controllers/protocol/emulator.h`, written
  as the scaffold):
  - The service gets a second interface next to the virtual pads: a Unix socket on which
    an emulator gets every physical controller by itself (buttons, stick, the three
    motion readings of each report with their times, the ring's raw flex, battery, how
    it is held and whose it is), and asks for the ring, lights and rumble. What it asked
    for ends with its connection.
  - In Eden, a driver of ours is the only source of controllers. The players' bindings,
    types and "connected" in the settings are no longer read: each player's controller is
    built from what the service says, live, and when a game takes a pair apart the left
    Joy-Con goes with the player Eden moves it to. Eden's other controller drivers (SDL,
    its Joy-Con driver, cemuhook) are not started; their source stays, so that the patch
    stays small against new Eden versions.
  - The ring is passed raw. Eden's pretend ring gets our ring's numbers in place of its
    own (rest 3700 and a range that covers 1474 to 6217, in place of 2280 and 2500), so
    the game calibrates against the real thing.
  - Only the controllers the service owns can play in Eden (Joy-Cons, the Pro
    Controller), as decision 5 of the brief has it.

### Built: the service's emulator socket and Eden fed from it (2026-11-23, night)

- The user, on the design: "There is no point adapting to something that expects buggy
  linux drivers in the way". Taken as: don't plug a driver of ours into Eden's input
  layer either (binding strings, GUIDs, its dead zones and stick filtering); write into
  the part of Eden that is the Switch's controller for the game. They also said their
  messages often wait in a queue and arrive outdated, so that line may predate the
  design summary; it fits it either way.
- **Service** (`controllers/protocol/emulator.h`, `EmulatorServer`): a `SOCK_SEQPACKET`
  Unix socket at `/run/user/1000/tvcontrollers/emulator`. A small test client got both
  Joy-Cons at 67 reports a second, 124 bytes each, the three readings of a report 5000 µs
  apart, and with the ring asked for its raw value (3685 to 3696 at rest), which the
  service stopped reading when the client left.
- **Eden** (`apps/eden/driver/tv_controllers.*`, placed in `src/hid_core/frontend/`, and
  `patches/tv-controllers.patch`: 43 lines in 7 files). `TvControllers` belongs to
  `HIDCore`, connects to the socket from a thread of its own and is a friend of
  `EmulatedController`: it sets style and connection of players 1 to 8 from the service's
  units and writes buttons, sticks, motion, battery and the ring's force straight into
  the state the HID services read. `ReloadFromSettings` hands over to it (the bindings
  are emptied, so every input device is a dummy), `SetPollingMode` and `SetLedPattern`
  go to it, and `NPad::SetNpadMode` and `MergeSingleJoyAsDualJoy` tell it when a pair is
  taken apart or put together, so the halves follow. Motion goes in as Eden's own
  Joy-Con driver would give it, acceleration `(y, -x, -z)` in g and rotation `(-y, x, z)`
  in turns a second, but all three readings of a report with 5000 µs each, where that
  driver passes one reading per report as 15000 µs. The pretend ring's constants
  (`hid_core/hidbus/ringcon.h`: "obtained from a real ring controller", rest 2280, range
  2500) are replaced by ours (3700, 2600), and the force is the raw value's share of
  that range, so the game gets the raw value back.
- First start with it: Eden's log has "Player 1 holds controller style 5: connected"
  (two Joy-Cons), then `SetNpadJoyAssignmentModeSingle` and "The game took player 1's
  Joy-Cons apart: the left one is now player 2"; the service's has "Eden wants the ring
  on Joy-Con (R)" and "has a Ring-Con attached". The game went past both attachment
  checks by itself to "Press In and Start", drawing the ring and the leg strap.
- The user pressed in and got into the game's setup: "It was asking about being in
  Canada or outside Canada. We are not in America. I said outside Canada and now the
  units are all imperial." Eden's default region is USA (`region_index=1`). Set to
  Europe (`2`) and the language to British English (`language_index=12`); the game then
  asks "UK" or "Outside the UK", the latter being kilometres and kilograms.
- **The service crashed** (SIGSEGV) when I killed Eden for that: dropping a client gave
  up its ring, that announced the change to all clients, the send to the dying one
  failed and dropped it a second time from inside the first. (My first fix, not deleting
  the socket notifier inside its own signal, was right but not the cause: it crashed
  again.) Now the client is taken out of the list before anything else. Checked by
  killing a ring-reading client three times: the service stayed up.
- A consequence seen on the way: the crash restarted the service, the user formed the
  pair again after the game had started, and the game stayed at the leg strap screen. It
  had asked for single Joy-Cons while nobody was connected, and Eden doesn't apply that
  to a pair that connects later. Open: a pair formed after the game started, and units
  that don't survive a service restart.
- Eden's log file is written late (lines only up to 3.8 s after a minute), so it can't
  be read for what just happened; its early lines can be missing as well.
- Not built yet: lights and rumble from the game (the service accepts the messages and
  ignores them), a Joy-Con held sideways in a game (its buttons are passed upright), the
  shell's part (tile, Home, stopping: Eden doesn't end on SIGTERM while a game runs),
  the IR camera.

- The user, on the game after that: "Looks locked up." Eden was alive, on the game's
  "Warm-up" question with the right half of the page blank; two screenshots three seconds
  apart were identical; the thread of the first emulated core (`CPUCore_0`) and the
  display threads (`vi`, `VSyncThread`) used no more processor time, cores 1 and 2 a
  little, and our `TvControllers` thread kept running. Every thread waits on a futex.
  SteamOS has gdb and eu-stack, but `ptrace_scope` is 1, so a running process can't be
  looked into; and a core dump would go to Valve's `steamos_log_submitter` (the
  `core_pattern`), so that wasn't provoked. Eden was restarted as a child of gdb (SIGSEGV
  passed through, the JIT lives on it), with a watcher that interrupts it when core 0
  stands still and has gdb print every thread's stack. Cause not known yet.
- The capture (51 s after the restart, 70 threads): no deadlock. All four cores sit in
  `PhysicalCore::Idle`, the HID and display services wait normally, `TvControllers` is in
  its `poll`, and one thread is `QtSoftwareKeyboardDialog::StartInputThread`: **Eden's
  on-screen keyboard is open.** The game asked for typed input, Eden opened a dialog
  window of its own for it and the game waits for the answer. The window wasn't on the
  screen because the by-hand start had only tagged the windows Eden had when it started.
  The "Warm-up" stop was most likely the same (the next question wants a number). The
  watcher's gdb ended that Eden with the capture. Restarted with a helper that tags every
  window of class `eden` once a second while Eden runs. For the shell this means: every
  window of a managed app has to be tagged, not only its largest.
- A follow-up from the user for later: "when we have user profiles, they should pass
  through to eden" (its user, and so the saves, follow who is using the TV). Noted in
  `apps/eden/DEVELOPMENT.md`.

### Ring Fit played (2026-11-23, late night)

- With every Eden window tagged, the keyboard dialog showed and the user got through the
  setup: "It is working. Played through the first level and finished a very short
  session." So buttons, the leg's and the ring Joy-Con's motion, the ring's raw value
  and the game's own calibration of it all hold up in play.
- "It was very confusing to type with the stick directions rotated in a weird way." Eden's
  keyboard dialog (`yuzu/applets/qt_software_keyboard.cpp`) moves by the stick's direction
  bits as the Joy-Con has them, and Eden turns nothing for a single Joy-Con. In the ring
  the Joy-Con sits on its rail, a quarter turned: its top to the player's left (worked
  out from where the rail is; not checked against the user's hands). Changed: while
  player 1's right Joy-Con has a ring attached, the dialog takes the stick as the player
  sees it (the Joy-Con's right is up). Only the dialog: the game gets the stick as it is,
  as on a Switch. Built and deployed; not tried yet.
- "There is a few graphical glitches that are hard to describe. Just some random geometry
  that shows up maybe once or twice in the first level." Not looked into. Eden's graphics
  settings are its defaults (`gpu_accuracy=1`, `resolution_setup=3`, Vulkan).
- `apps/eden/try.sh start|stop` now does the by-hand start that was typed out all
  evening (transient unit from Eden's folder, the window tagger, the base layer entry),
  until the shell starts Eden itself.

### Home and a parked game (2026-11-23/24, night)

- The user: "Home button needs hooking up for sure. And no idea how the emulator handles
  persisting game state across suspends and so on. On the switch, the game can keep
  running for a very long time. It's basically suspended in the background until you
  bring it back."
- Facts: Eden has no save states, so a game is only kept by keeping the process and
  pausing it; that survives Home, other apps and the machine's sleep, not a reboot, an
  update or a crash. Its own pause (`MainWindow::OnPauseGame`, `emu_thread->SetRunning`)
  stops the emulated clock; freezing the process from outside (SIGSTOP, the cgroup
  freezer) would let the host's monotonic clock run on and the game see the gap. Ring Fit
  running: 8.0 GB resident (5.6 GB of it shared memory, the emulated machine's RAM) of
  the machine's 15 GB, and 4.3 of 8.6 GB video memory in use. `pauseWhenInBackground`
  exists but goes by Qt's window focus. The shell ignores controller input while it isn't
  on screen.
- Decided by the user: **a parked game stays until it is closed, and the TV asks when
  another game starts** (not closed by itself); **after sleep or a dropout the Joy-Cons
  need L+R again**, as now (not rejoining by themselves). So Eden has to cope with a pair
  that is formed while a game runs; not built yet.
- Built, not deployed (the deploy needs the user's go-ahead: it stops the running Eden
  and restarts the service and the shell):
  - **Eden** speaks MPRIS as far as the shell uses it (`apps/eden/driver/tv_player.*`:
    `org.mpris.MediaPlayer2.eden`, `PlaybackStatus` with its change signal, `Pause`,
    `Play`), hooked to the main window's own pause and continue, and tells the controller
    service when a game is being played (`Playing` in the protocol).
  - **The service** holds its virtual pads neutral while an emulator's game is being
    played, so the Joy-Cons are the game's alone; Home still reaches the shell.
  - **The shell**: Eden is a managed app (`eden.service`, class `eden`, app id
    0x7E000003) with every window of its class tagged; a "Ring Fit Adventure" tile on
    Home; leaving with Home pauses it and it stays (no quit timer); opening the tile
    continues it; starting a Steam game from the shell with it parked asks "Close it and
    play", "Keep it open and play" or "Cancel"; it is paused before the machine sleeps.
- Not there: closing a parked game from its tile (only the question above closes it); a
  Steam game started from Steam's own screens isn't asked about; an Eden started outside
  the shell isn't shown or paused by it; the tile belongs in the Games place, which only
  holds Steam's library so far.

- Deployed with the user's go-ahead (22:11). Checked from outside first: started as
  `eden.service`, Eden's `PlaybackStatus` went to "Playing", `Pause` made it "Paused",
  the service logged "Eden is playing" and "Eden is not playing", the shell "is running",
  "window … tagged with app ID 2113929219", "is playing". Stopping the unit left it
  "failed" (killed after the stop timeout), so the unit now ends by SIGKILL and counts
  that as clean.
- The user then tried it, as the logs show: the tile started Eden and the shell put its
  id first in the base layer; "Home on a Joy-Con" → "pausing eden.service", the shell's id
  first again, "is not playing"; the tile → "continuing", playing; Home → parked again.
  Twice round, no errors.
- Seen in the service's log on the way: the ring stayed wanted while the game was parked.
  Changed in `TvControllers::SetPlaying`: a paused game gives its ring up and asks for it
  again when it carries on.
- **A pair formed while the game runs** (needed because Joy-Cons come back needing L+R).
  `NPad::SetNpadMode` now tells `TvControllers` what the game last asked for a player's
  Joy-Cons, also when nobody is connected at that moment; when a whole pair is applied to
  a player whose Joy-Cons the game wants apart, `TvControllers` has the HID service do
  the split again (a callback the service sets, which calls `SetNpadMode` as the game's
  own request does), and the halves follow as before. A new start forgets it. Built and
  copied to gabecube; the parked game still runs the build before it. Not tried.
- Root-level windows of class `eden` with a game parked: 3. (xdotool had counted 10,
  including windows inside the main one.)

- The user's go-ahead to close the parked game ("Ok. Go ahead."): `eden.service` stopped
  and ended "inactive"; the shell logged the window gone, the service "Eden disconnected"
  and the ring given up.
- Two follow-ups from the user with it:
  - "That tile should really get art from the game somehow. Especially when there are
    more games. I wanted ring fit to work first because that's the one I play a lot. But
    there is the whole Zelda collection." So: Switch games as a library with their own
    art, in the Games place, not one tile on Home. Not started. Their remark on that
    plan: "Probably a Zelda library to be honest". To ask when designing it: whether
    that collection is only Switch games, and whether Zelda wants a place of its own.
  - "Ringcon in the home interface: probably should be treated just like a rotated
    joycon?" Built in the service, not deployed: a right Joy-Con knows whether it sits in
    a Ring-Con (`JoyCon::inRing`: what its rail said last, asked while the ring is read
    and once by a probe when a pair is formed, which switches the second processor on
    for that moment only). A pair whose right Joy-Con is in the ring gives the virtual
    pad that Joy-Con as held a quarter turned, its top to the player's left: the stick as
    the player sees it on the pad's left stick, and the four buttons by the same rule as
    every grip (printed B is on the right and is A, Y below is B, A above is X, X on the
    left is Y). The leg's Joy-Con keeps its buttons. The game is not affected: an
    emulator gets the Joy-Cons as they are.

- Deployed with the user's go-ahead (22:23). Both Joy-Cons were ready and waiting for
  L+R; no pair had been formed a minute later, so the probe for the ring wasn't seen yet.
- An idea from the user, "a silly followup", for later: the Ring-Con itself as the way
  to steer, everywhere: "Squeeze to confirm, Pull to cancel, Rotate left/right for going
  left/right, Point up/down for up/down. And then it can apply everywhere..." It would be
  one more way a pair with a ring feeds the virtual pad. Its cost: the ring would have to
  be read all the time the pair is in use outside a game, which keeps the Joy-Con's
  second processor on.

- The user formed the pair: the service logged "Joy-Con (R) … sits in a Ring-Con" right
  after "player 1 is … as a pair", so the probe works. Their verdict on the directions:
  "It is reversed". So in the ring the Joy-Con's top points to the player's **right**,
  not left as I had worked out from the rail: the same quarter turn as a Joy-Con held
  sideways. Changed to that in both places: the pair's virtual pad (stick as for the
  sideways right Joy-Con; printed X is A, A is B, Y is X, B is Y) and Eden's keyboard
  dialog. Built and deployed (22:26; the service restarted, so L+R again). Not confirmed
  yet.

- The user on the turned grip: "All good." Seen in the service's log from their session
  with the newer Eden: on Home, "Eden is not playing" and "Eden no longer wants the ring";
  on opening the tile, "Eden is playing" and "Eden wants the ring" again. So a parked
  game gives its ring up.
- The user: "The same fix we did with the home button press affecting YouTube needs to be
  done with the emulator. Maybe in a more general way?" That fix (commit 2edabf1) kept
  the repeats and the release of the press that opened YouTube from its page. Here it is
  the press on the game's tile: still down when the game carries on, so the game sees it.
  Made a rule in place of a special case: **a press belongs to whoever had the
  controller when it went down.** When a controller changes hands, what is held at that
  moment stays released for the new owner until it is let go; a stick that is pushed
  stays centred until it has been centred.
  - TV → game: in `TvControllers` (Eden), at the moment a game is about to carry on
    (`SetPlaying(true)`, now called before the main window resumes it).
  - Game → TV, and at forming: in the service's `Unit`, when its virtual pad gets the
    controller back from a game and when it is created. So the L and R that form a pair
    no longer reach the pad as shoulder buttons either.
  Built. Eden copied to gabecube; the service not deployed, because the user was in the
  middle of a game ("Playing") and a restart breaks the pair up.

- The user corrected their wording ("Or rather confirm/open button press on home"),
  which is what was built, and said "Yes, deploy": the service was deployed at 22:34
  with the game parked. They formed the pair again ("player 1 is … as a pair", "sits in a
  Ring-Con"; Eden had reconnected). Whether Eden took the pair apart again can't be read
  yet: its log file is written late.
- A follow-up from the user: "'Right click'/long press on tiles should bring up a menu
  that has 'close' and 'force close' in it." Built, the shell not deployed yet:
  - On the Home place OK now opens a tile when it is let go; held for 0.6 s it brings up
    the tile's menu: Open, and for a loaded app Close and Force close. `ChoiceDialog`
    ignores the repeats of a key held from before it opened.
  - Close ends the program its own way: YouTube's page is unloaded; Jellyfin's and
    Eden's units are stopped (SIGTERM). Force close kills the unit's processes
    (`ManagedApp::kill`, systemd's `KillUnit` with SIGKILL).
  - For Close to work on Eden: Eden reacts to SIGTERM by closing, which asks "Are you
    sure you want to close Eden?" in a dialog first (`ConfirmClose`); that hidden question
    was why stopping it hung earlier in the evening. Our build sets
    `confirm_before_stopping` to "never" at start, and `eden.service` goes back to the
    ordinary stop, with a kill after 15 s. Not tried yet.

- The user: "we should look into the various context menus from the browsers and apps
  and probably turn them off". Looked: the shell's YouTube view (Qt WebEngine) had
  nothing against the browser's own context menu, which a right click, a long touch or
  the Menu key (a controller's Menu button is that key) brings up; now refused
  (`onContextMenuRequested`). Jellyfin Desktop's page is a Qt WebEngine view too and
  doesn't refuse it either (the only "context menu" in its `webview.qml` is its tray
  icon's); whether one shows there in the TV layout wasn't tried, and turning it off is a
  one-line patch plus a rebuild. Eden shows none over a game.

- The user: "No menu in jellyfin." So Jellyfin Desktop stays as it is.
- A bug from the user: "Sliding the joycon out of the Ringcon keeps it in the rotated
  input mode". As built, the rail was only asked when the pair was formed. Looked for a
  sign that costs nothing: the right Joy-Con's reports through the evening have no
  button bit that changed when it went into or out of the ring (the "charging grip" bit,
  0x8000, never showed), so the ordinary report doesn't tell. Changed: while a pair's
  right Joy-Con is known to sit in a ring and is in use, the unit keeps the ring read
  (a fourth user of it, the grip), so the missing id is noticed within 150 ms and the pad
  goes back to the upright grip. After two minutes without any input from that Joy-Con
  the reading stops, and its next input asks the rail again. The other direction, a
  Joy-Con slid into the ring after the pair was formed, is still only noticed at the next
  L+R or when a game reads the ring.
- With that the ring's value would have gone over the session bus 66 times a second
  whenever the ring is read; `RingFlex` is now only sent while someone asked to watch
  (the shell's test).
- Built; not deployed: the classifier asks for the user's go-ahead for each restart of
  the service, and the shell's restart for the tile menu is still waiting for an answer
  too.

- With the user's "Yes": the service (22:45:25) and the shell (22:45:28) deployed. The
  shell came up on screen, found the parked Eden ("eden.service is running", its window
  tagged again) and left it parked. Not yet tried by the user: the tile menu, the ring
  being slid out, the change-of-hands rule, and a pair formed again during a game.

### Stick presses multiplied; a Joy-Con slid into the ring (2026-11-23, late night)

- The user, back from trying: the tile menu works and Close works (Force close not
  tried); YouTube's context menus are gone. And: "It seems after opening the game, the
  joycon has a very high repeat rate outside of it, or somehow it produces multiple
  events?"
- Not the buttons: the service's log and the shell's "button down" lines agree, one per
  press. The stick: the shell's "stick key" lines flip between a direction and none
  every 8 ms (629 lines in a quarter of an hour, 300 of them "none"). Cause, in the
  shell's `GamepadInput`: one stick position for all controllers. Measured with nothing
  touched for 4 s: "TV Controller 1" (ours) and "Microsoft X-Box 360 pad 0" silent,
  "Microsoft X-Box 360 pad 3" (another of Steam's virtual pads, presumably the Steam
  Controller's) sending about 200 events a second on each stick axis, values of a few
  hundred to a thousand: its noise at rest. Each of those overwrote the pushed stick,
  the direction dropped, the next report of ours raised it again, and every rise was a
  press. Nothing to do with the game as such; it shows whenever that controller is
  awake. Fixed: a stick position per controller, and the one pushed furthest decides.
- Steam's log for the same minutes, for the record: on every change of the focused
  window Steam reloads the controllers' configuration ("OnFocusWindowChanged to game
  window type: AppID 1040187393" for the shell, "…395" for Eden, the "Last Resort"
  gamepad templates each time). It doesn't switch to a desktop layout.
- The user also wants the other direction: "turning a joycon into a ringcon by sliding
  the joycon in". Nothing in the reports says so either. Built: a pair's right Joy-Con
  that isn't known to be in a ring and has lain on its side for a second (gravity along
  its width, more than 0.7 g, less than 0.5 g along its length: how it sits in a ring
  that is held up) has its rail asked, at most every six seconds, and not once the
  Joy-Con has had no input for two minutes. With the ring found the unit keeps reading
  it, as before.
- Both deployed with the user's "Yes" (service 23:03:55, shell 23:03:58). The shell is
  on screen and found the parked Eden again; both Joy-Cons are ready and wait for L+R.
  Not tried yet.

- The first real try of a pair formed again while a game is parked (the service's restart
  at 23:03, L+R at 23:04:06, the tile at 23:04:18). The user: "Reopened the game that was
  running in the background and it is confused about the joycons". The game showed
  "Attachment Guide: Hold the Joy-Con (L) in your hand and press any button." Eden's log
  has the sequence: "Player 1 holds controller style 5: connected", "Player 1's Joy-Cons
  are taken apart again, as the game asked before", "the left one is now player 2", and
  then "Player 2 has no controller any more". A bug of mine in `OnControllers`: the loop
  applied each player from a copy of the seats made before it started, so player 2, who
  had just been given the left Joy-Con by the split, was applied as empty and
  disconnected. Fixed: each player's seat is read just before it is applied. Built and
  copied to gabecube; the running game still has the bug, so it can't get its left
  Joy-Con back and has to be closed and started again.
- Worth knowing: Ring Fit has its own screen for a Joy-Con that went missing and waits
  for a button on it, so with the fix a re-formed pair should be picked up by the game
  itself.

- The user closed that game with Force close from the tile menu, its first use: the
  shell logged "killing eden.service", the unit ended "inactive" with result "success",
  no Eden process was left, and the service logged "Eden disconnected".

- With the fixed build the user tried the pair formed again while the game was parked:
  "Ok. That worked." So the whole round holds: tile, Home, park, Joy-Cons away and back
  with L+R, continue.

- Committed by the user (8f366e7). Their word on what is left (2026-11-23, around
  midnight): the graphical glitches are not ours to chase ("They were very minor");
  "Rumble is definitely a thing in Ring Fit, should work"; lights: "not sure if there is
  any?" (there are only the player lights: on a Switch the ring's Joy-Con shows player 1
  and the leg's player 2, here both show the pair's number; cosmetic); the IR camera
  "would be indeed interesting"; user profiles "apply to photos, youtube, eden, probably
  some of the settings. So it is an another system that we need to build from the ground
  up." And on the evening as a whole: "this was a pure vibes operation for the most part.
  Going over the code and looking for refactoring and architecture improvement
  opportunities is a must." The lists in `apps/eden/DEVELOPMENT.md` and
  `controllers/DEVELOPMENT.md` and the brief now say so.

- Housekeeping the same night, on the user's word: the test clients used all day lived in
  the session's scratch folder, which is in memory only on the development machine and
  gone at shutdown; the ones worth keeping are now `controllers/tools/` (the emulator
  socket's client and the four cemuhook clients). The recon scripts of the morning, the
  temporary Eden binding script and the screenshots were left behind: what they found is
  in this log. `apps/eden/try.sh` is removed: the shell starts Eden.

- The user on the player lights, which differ from a Switch only in what the leg's Joy-Con
  shows: "If it indeed has no effect aside from that, then it's fine", "Playing the game,
  nobody will really notice anyway", and "we don't worry about the controller LEDs in
  Ring Fit". Left as they are; off the list.

- The user asked for "a short and sweet top level README.md" and noted that parts of
  `CLAUDE.md` "sound like a README", some "a little bit outdated", some that "probably
  should live elsewhere". Done as: a top-level `README.md` (what it is, what is where,
  how it is built); a top-level `DEVELOPMENT.md` that takes the brief's decisions,
  hardware, apps table, Waydroid caveats, open questions and ideas, brought up to date
  (Eden in place of "no emulator installed", the apps as they are now, the Steam Machine
  as the only source); and `CLAUDE.md` cut down to how to work on the project, with
  pointers. The brief's "first task: reconnaissance" section is gone: it was done on the
  first day and its answers are at the start of this log. The protocol references moved
  to `controllers/DEVELOPMENT.md`. Three working rules that had only been said in
  conversation are now in `CLAUDE.md`: ask before each deploy, the user runs sudo,
  secrets stay on gabecube.

- The setup as of 2026-11-23, from the user: "Current setup is the old monitor via DP +
  bluetooth to the soundbar. The soundbar goes to sleep when idle and doesn't wake with
  the machine automatically. It's all temporary". (The brief had said HDMI and an analog
  cable.) `DEVELOPMENT.md` says so now.

- The project has a name: the user called the repository GabeTV
  (https://github.com/Dethware/GabeTV; "GabeTV for the gabecube"). It is public. The
  top-level documents carry the name; the programs keep theirs (`tvshell`,
  `tvcontrollers`). The local checkout's remote still says `Dethware/SteamTV`, the name
  before; GitHub redirects it.

- For next time, from the user (2026-11-24): "Those choice controls in the settings.
  Maybe they could instead be more like classical combo boxes, and not automatically
  capture the input/cursor when they are focused. I have gone in those power menus and
  accidentally changed the timeouts too many times." Noted in `shell/DEVELOPMENT.md`
  under Next. It is the same wish as with reordering the controllers: nothing changes
  without a deliberate step.
- And: "I think youtube should be a separate process/app so we stop rebooting it every
  time we make a change to the shell". Noted there too. With it: "it is about the shape
  of things. YouTube already has its own TV screen form factor and wouldn't integrate
  into the shell anyway"; "The shell should still carry configuration for youtube,
  because I don't want to put that in some youtube web ui hack."
- On the shell's structure: "I'd split take src and qml and split them by topic instead of
  by file type. nobody looking at this cares about the file types too much, but
  semantically, certain things belong together. like all the photos stuff should be in a
  photos module. everything dealing with Steam games should be in a steam module, etc.
  There might be some common controls and code. that can be in a common module".
- On describing apps: "There is probably some more structured way to describe the apps,
  and what configuration they have, that the shell could consume. We can just keep that
  in mind as we add more and have more information about what such an interface would
  need." So: wanted, deliberately not designed yet.

- The log keeps its details (2026-11-24). I had taken the photo server's host name and
  the controllers' Bluetooth addresses out because the repository is public; the user
  removed that commit again: "I think it's fine to have them. The log is mostly a
  reference for you with reasons why things were done, and the details can help." So
  device addresses and internal host names stay; secrets (keys, tokens, sign-in details)
  stay out, as before. `CLAUDE.md` says so.

- Shell layout agreed in conversation (2026-11-24): one QML module per topic (shell,
  common, session, power, audio, photos, steam, apps, youtube, controllers, assistant).
  The user's corrections: the volume display doesn't belong with power ("they seem like
  something that should go into some sort of overlay we don't have yet"), so `audio/`
  for now and an overlay layer later; NowPlayingButton to `audio/`; the app logos stay in
  `apps/` until apps are defined outside the shell: "a definition of what an 'installed'
  app is, which includes a manifest with its name and other details along with an icon
  file".

### The shell by topic (2026-11-24)

- On the user's "let's do it": the shell's `src/` and `qml/` are gone; each topic is a
  folder that is one QML module (`TvShell.Common`, `.Session`, `.Power`, `.Audio`,
  `.Photos`, `.Steam`, `.Apps`, `.YouTube`, `.Controllers`, `.Assistant`), a static
  library linked into the program, with `TvShell` itself keeping `Main.qml`, `TopBar.qml`
  and `SettingsPage.qml` at the top. Done the way Qt's "Writing QML Modules" describes
  for several modules in one binary: `qt_add_library(… STATIC)` + `qt_add_qml_module`,
  the plugin targets linked into the program and `Q_IMPORT_QML_PLUGIN` in `main.cpp`,
  `QT_QML_OUTPUT_DIRECTORY` for the tools. `WebKeys` went to YouTube (it only filters
  the YouTube page's keys); `make-places.py`, a build-time tool, stays at the top.
- One dependency had to turn round: the network layer (common) read the Immich
  configuration (photos) itself. Now the photos module hands it a rule at start that adds
  the API key and prefers the cache for an asset's images.
- Checked: it builds; qmllint gives the same 34 warnings as the old layout (built and
  linted from a worktree of the commit before), after the moved files importing their
  own module where they use its C++ types and the session and YouTube modules declaring
  QtQuick as a dependency (for the `QWindow` of their `window` properties); a headless
  run starts with no QML errors. Not deployed yet.

- The dependencies after the move, as the user asked: a star. The topic modules depend on
  `common` at most (`audio` on `apps` for one logo); the top module imports all ten, and
  `Main.qml` (678 lines) creates their objects and holds 64 places of cross-module glue.
  The user: "there are definitely some opportunities for decoupling and generalizing the
  communication between the core and the modules. let's keep that in mind as we add more
  things." Noted in `shell/DEVELOPMENT.md` (Next), not designed ahead.

- Deployed with the user's go-ahead (23:09). The shell came up and took the screen, and
  the screensaver loaded "4445 photos, shuffled" from Immich: the API key now goes through
  the photos module's rule, as intended.

### Wake-ups on 2026-11-24

- Before that deploy gabecube didn't resolve: it was asleep. The user woke it, "with the
  remote?", and "The front LEDs were lit up", and noted that "earlier today, it looked
  like it got randomly woken up by something".
- The day in the journal: suspended at 00:11:32, 03:58, 11:12, 11:43, 12:45, 20:49,
  21:34; woke at 00:12:11 (39 s later), 10:42, 11:13:47 (80 s later), 12:15, 19:32,
  21:03:50 and 23:08:10. Each time it went to sleep again 30 minutes after a wake with
  nobody there, which is the shell's idle chain. The remote connected 80 to 90 ms after
  every resume, so its connecting says nothing about what woke the machine: it is always
  calling (see "Waking the machine with the remote").
- The kernel doesn't say what woke it: no wake-source line in the log, the wakeup
  counters in `/sys/class/wakeup` last changed about 25 hours after boot (the Bluetooth
  adapter `1-5` at 13 events, the power button `PNP0C0C` at 2), so none of today's
  wakes counted there, and `/sys/power/pm_wakeup_irq` says 9 (the ACPI interrupt, which
  most wake-ups go through).
- The 39 s and 80 s wakes look like the remote waking it by itself, as on 2026-11-22
  (then: after it had been disconnected at suspend). Whether a remote button press woke
  it at 23:08, or its calls did and the press only came after, can't be told from this.
  Earlier the conclusion was that a button press can't wake it.

- The user wanted wake-ups logged ("Yes, log wake-ups"). `system/wake-log`: a user service
  that follows logind's `PrepareForSleep` (through `gdbus monitor`) and at each resume
  writes a report to the journal: time asleep, `/sys/power/pm_wakeup_irq`, the wake
  counters that moved, the kernel's lines from the sleep, and the first seconds after
  (inputs appearing, Bluetooth connections, controller presses). Installed 23:12. A dry
  run of the report for the 23:08 wake: 5911 s asleep, interrupt 9 (ACPI), no counter
  moved, nothing in the kernel log between "suspend entry" and "suspend exit". For the
  kernel to name the wake event, `/sys/power/pm_debug_messages` must be 1 (it is 0); the
  user runs the printed sudo commands once (a tmpfiles.d entry and a keep-list entry).
  Not seen on a real resume yet.

### Two ways of going to sleep (2026-11-25)

- `pm_debug_messages` is 1 since 00:22 (the user ran the sudo commands). The wake log
  reported three resumes this morning.
- The user: picking up the remote, without pressing anything, woke the machine. "When it
  is suspended automatically or from the remote, the LED strip in front is still lit up.
  It can be woken up from this state by the remote. When done manually by pressing the
  power button on the machine, the LED strip goes off. It cannot be woken up." Asked
  whether these are different power states.
- The reports:
  - 00:51:41 → 08:08:20 (7 h 17 min): interrupt 9 (ACPI), the Bluetooth adapter `1-5`
    counted a wake. The remote connected 64 ms after the resume.
  - 08:38:20 → 08:43:09 (289 s): interrupt 1 (i8042) first, and `1-5` counted a wake too.
  - 08:55:45 → 08:56:09 (24 s): interrupts 9 and 1, `serio0` counted two, `1-5` nothing.
    This one was put to sleep by the power button and woken by it again (i8042 is how
    the button arrives here, besides ACPI).
- **It is the same sleep every time:** s2idle, the kernel's only choice
  (`/sys/power/mem_sleep` is `[s2idle]`), with the same PEP transitions and SMU idle mask.
  What differs is what happens before it:
  - The shell suspends through logind after 30 minutes of idle with the screen off. The
    remote's Power button doesn't suspend at all: the shell holds the suspend key and
    turns the screen off (08:50:54 and 08:51:16 today were that).
  - The machine's power button goes to logind ("Power key pressed short"), then
    `steamos-powerbuttond` hands it to Steam, which plays its own suspend ("PrepareForSuspend",
    the `steam_os_suspend.webm` movie) and suspends through logind (`dbus-send`) 2 s
    later.
- **The LED strip** is `valve-leds` (17 LEDs in `/sys/class/leds/valve-leds[0..16]`, a
  driver of Valve's). Its files `brightness`, `brightness_scale`, `effect`, `enabled`,
  `multi_intensity` belong to the user `deck`, so Steam drives it itself: `brightness_scale`
  was last written at 08:56, the resume. *Inferred:* Steam turns the strip off as part of
  its own suspend and back on at resume; when the shell suspends, Steam only hears of it
  ("Suspend notification: entering") and leaves the strip alone. Not looked at what it
  writes.
- **The remote:** before every one of the shell's suspends, here and on 2026-11-24
  (20:49, 21:34, 00:51, 08:38), the shell logged "remote gone" 1 to 3 s before "idle for
  1800 s … suspending". The shell's idle and the remote's own idle both count from the
  last press on the remote; *inferred:* the remote drops its connection after just under
  30 minutes untouched, so the shell always suspends with the remote disconnected. At the
  power button press the remote had been used 4 minutes before and was still connected,
  so the suspend scan's duplicate filter keeps it from waking the machine, as found on
  2026-11-21.
- **But a disconnected remote doesn't call all the time.** The user: "If the remote was
  waking up the machine by poking it all the time, it wouldn't be a weird coincidence
  where I pick it up and the machine wakes up at the same moment." The night agrees: from
  00:51 to 08:08 the remote was disconnected and the machine slept 7 hours, until it was
  picked up. The conclusion of 2026-11-22 ("always calling") came from a remote that had
  just been cut off with `bluetoothctl block`, watched for 10 minutes. *Inferred, to be
  observed:* the remote calls for a while after losing its connection, then sleeps itself
  until it is moved or pressed, and calls again. The 39 s and 80 s wakes of 2026-11-24
  would be the first kind, 08:08 today the second.
- So the LED and the remote are two separate things that happened to go together: the
  LED shows who put the machine to sleep (Steam or the shell), the remote's wake depends on
  whether it was connected when the machine went to sleep.
- To observe this, the wake log now also writes, as the machine goes to sleep, which
  Bluetooth devices are connected, and in each report who asked for the sleep (logind's
  lines). Open: does a disconnected remote wake the machine soon after a sleep starts and
  then never by itself; does the power button with the remote untouched for 30 minutes
  give LED off and a remote that wakes it.
- The new wake log, installed 09:11, saw two sleeps, both from the shell's idle:
  - 09:26:09 → 09:35:53 (584 s). "Bluetooth connected: nothing" (the shell's "remote
    gone" at 09:26:02). Interrupt 9; counters moved on the Bluetooth adapter `1-5`, and
    also on the second USB controller `0000:07:00.4` (with nothing plugged in) and its
    bridge; the kernel named GPIO 58 active at resume, where the other resumes name GPIO 0
    or 18. Nobody was around (the machine went to sleep again by the idle chain at
    10:05:54). Not known what woke it.
  - 10:05:54 → 10:32:00 (1566 s). "Bluetooth connected: nothing" (remote gone at
    10:05:50). Interrupt 1 (i8042) first, `1-5` counted one. The user: "Picked up the
    remote, again with no button presses. The machine woke up by me just picking it up."
    The remote connected 148 ms after the resume.
- So twice now, picking up a remote that had disconnected before the sleep woke the
  machine, and a remote left alone didn't wake it for 26 minutes or 7 hours. The remote
  disconnects itself 4 to 7 s before the shell's 30-minute suspend each time.
- The user asked whether the remote has a "ready" state it wakes to when touched, without
  a press. Looked up: a Google Store spec sheet for the Chromecast with Google TV voice
  remote reportedly lists an accelerometer; Google never announced a feature for it, and
  users on Google's forum report the remote turning their TV and Chromecast back on when
  merely moved (sources: gizmochina.com/?p=354319, mobilesyrup.com 2020-11-17,
  googlenestcommunity.com "Chromecast Remote Draining Batteries Quickly"). One forum
  answer by a community specialist says it has no motion sensor; the observations here
  disagree.
- Seen here while the machine was awake (2026-11-24): the remote dropped its connection
  at 02:58:27, connected again at 03:16:46, and the first key arrived only at 03:17:20,
  34 s later. So it reconnects on being picked up, before any press.
- *Inferred:* the remote sleeps after about 30 minutes untouched and drops its
  connection; moved, it wakes and calls the host to reconnect, so the first press works
  at once. That call is what wakes gabecube. It never calls while lying still, which is
  why the machine sleeps for hours. (The 2026-11-22 trace of continuous calls was a
  remote that had just been blocked, before it went to sleep itself.)
- Useful later: a remote that connects while the machine is awake means someone picked
  it up, before they press anything (DEVELOPMENT.md decision 4).
- The user has never seen a Chromecast turn the screen on from this movement. Their
  reading: the Chromecast, "a very underpowered device", uses the pickup to wake into a
  state where it can answer the buttons quickly, so that the wake-up feels quicker; the
  screen stays as it is until a press. On gabecube the same signal wakes the whole
  machine, and the shell then turns the screen on and stays awake for its 30 minutes.
- Decided by the user: the remote needs a ready state ("if I keep using it, does need the
  ready state"): a wake by picking up the remote leaves the screen off until a press, and
  goes back to sleep without one. The other controllers keep their behaviour: "I don't
  think the other controllers have such a feature at all, so I don't think we should
  change their behavior without more thought put into it."
- The user also asked for more observation of the ways to put the machine to sleep, which
  all behave differently. What each does, read from the code and today's journal, with
  what to expect (*inferred* where not seen):

  | Way | What happens | LED strip | Remote at sleep | Remote wakes it |
  |---|---|---|---|---|
  | Power on the remote | The shell turns the screen off; the machine stays awake (then the shell's idle timer, below) | — | — | — |
  | The shell's idle timer | 30 minutes idle with the screen off: the shell suspends through logind | On (seen) | Disconnected (seen four times) | Yes, when picked up (seen) |
  | Hold Power on the remote → power dialog → Sleep | The shell suspends through logind at once (`PowerActions::suspend`) | On (*inferred*: Steam isn't involved) | Connected (*inferred*) | No (*inferred*, duplicate filter) |
  | Power button on the machine | logind → `steamos-powerbuttond` → Steam's own suspend, 2 s later | Off (seen) | Connected if used in the last 30 min (seen once) | No (user) |
  | Steam's own power menu → Sleep | Not looked at; *inferred:* Steam's own suspend, as for the power button | ? | ? | ? |

  The user: "What workarounds we did with the remote up to now was done based on incomplete
  information, so I think we need to just drop it and do it based on what's true."
  What rests on "the remote can't wake the machine": Power as screen off (the shell's
  `handle-suspend-key` lock, `togglePower`), the key map sending Power as the sleep key,
  the power dialog leaving the remote connected when it switches off controllers, and the
  plans to wake through an IR receiver or CEC. Decided: these stay as they are until the
  redesign; the redesign is built on what the observations show.

  The wake log's "going to sleep" and "asked by" lines tell these apart; the power dialog's
  Sleep shows as `tvshell` with no "idle for 1800 s" line before it.
- The user asked whether anything exists for reading the remote's accelerometer or setting
  its sensitivity, suspecting that people walking by wake the machine. Looked up:
  - Nothing public: no setting on Google's side, no documentation, no project that reads it.
    The forum thread above asks how to turn the motion wake off and has no answer.
  - Google's reference remote firmware (`refDesignRcu`, checked out at `66b7eb9`) has no
    accelerometer at all. The Chromecast remote runs other firmware (TI chip), so its
    motion code isn't public.
  - What the reference firmware does have explains how an Android TV box tells a press from
    a pickup: pressing one of a set of **wake keys** (by default Assistant, Home, Power,
    Input and the app keys) while disconnected sends a **wake packet**, an advertisement
    with its own content, before it reconnects as usual (`app_start_send_wakeup`,
    `app_custom_wakeup_key_load` in `vendor/827x_ble_remote/`). The box, asleep, wakes on
    that packet only. The wake keys and the packet's format are part of the remote's
    stored settings, which the reference firmware lets a host rewrite over Bluetooth
    (`APP_DATA_UPDATE_OVER_BLE`). Our machine's Bluetooth wakes on any advertisement from
    a device on its accept list (the suspend scan found on 2026-11-21), so a reconnect
    after a pickup is enough.
  - *Inferred, not tested:* if the Chromecast remote sends such a wake packet for key
    presses, a key press and a pickup look different in the air. Observable with `btmon`
    while the machine is awake and the remote has dropped its connection: pick it up and
    watch, then press a key and watch.
  - The remote itself, listed and read over bluez once the user woke the machine: the same
    services as on 2026-11-21, none for motion. Device Information: model `A0`, firmware
    `26.7`, hardware `PVT/MP`, software `26.7-GLOBAL`, manufacturer `Google Inc.`. The
    vendor service `6c6f6701-…` ("log" in its first three bytes) has one readable
    characteristic, `6c6f6705-…`: 120 bytes, a run of `be` fill, then 32-bit values that
    read as a Cortex-M fault record (`0xE000ED10` and `0xE000ED08` are the core's system
    control registers, `0x1000….` ROM and `0x2000….` RAM addresses). *Inferred:* the
    remote's last crash or reset, kept for Google; nothing to set.
  - The machine's side has one switch per device, bluez's `WakeAllowed` (yes for the
    remote). Turning it off stops every wake from the remote, presses included.
- Over the air, a pickup and a press compared, with `btmon` while the machine was kept
  awake by a sleep inhibitor (the filter kept only the remote's adverts and connection
  events, nothing with a key):
  - 13:26:34 the remote dropped its connection by itself; the machine went back to its
    passive scan, which starts a fresh duplicate filter. **Not one advert in the next
    10 minutes**: lying still after dropping, it didn't call at all this time.
  - 13:36:36.260, picked up without a press (reported): one `ADV_IND`, the same as on
    2026-11-22 (flags `0x05`, appearance Keyboard, HID and Battery, Google's data all
    `ff`), RSSI −48 dBm. The kernel connected 28 ms later.
  - 14:06:36 it dropped its connection again, exactly 30 minutes after that connection,
    untouched in between.
  - 14:07:19.170, Home pressed with the remote lying flat (reported): **the same
    `ADV_IND`, byte for byte**, RSSI −52 dBm; connected 37 ms later. The shell got Home
    at 14:07:19.404, 0.2 s after the connection: the remote keeps the press and sends
    it once connected. The release came at 14:07:20.224, and in between X's key repeat
    turned the one press into seven Home presses in the shell.
  - So this remote sends no wake packet: a pickup and a press look the same to the
    machine's radio, and nothing at that level can let one through and not the other.
    They differ only once connected, by whether a key follows within a moment. That is
    what the ready state has to go by.
- The user asked whether the time the remote stays connected (30 minutes) can be
  changed, since after a walk-by the machine has to stay awake until the remote lets go.
  Nothing on the remote sets it (none of its services has anything for it, listed
  above). Google's reference firmware, for comparison (`vendor/827x_ble_remote/app.c`),
  uses much shorter times: it drops an idle connection after 30 s
  (`CONN_IDLE_ENTER_DEEP_TIME`); when the host drops the connection it calls to come
  back for 2 minutes (`ADV_IDLE_ENTER_DEEP_TIME`, 120 s) and otherwise for 5 × 2 minutes
  ("adv 10 mins"), then sleeps until a key wakes it. The Chromecast remote's own times
  differ (30 minutes connected), but it may follow the same pattern after the host drops
  it: on 2026-11-22, cut off with `bluetoothctl block`, it was still calling after 10
  minutes, which is where that watch ended. Not measured: when it goes quiet. That time
  is the only lever on our side: the host can drop the remote and keep it out until it
  is quiet, then sleep; the remote can't be used in between.
- The redesign, proposed from the above and agreed (the user, on the 30 minutes awake
  after a walk-by: "Accept 30 minutes"):
  - The shell sleeps only once the remote has let go of its connection by itself (at
    once if it isn't connected). Then the remote is quiet, and moving it wakes the machine.
  - The remote's Power and the power dialog's Sleep turn the screen off at once and put
    the machine to sleep as soon as the remote lets go, at most 30 minutes later.
  - After a sleep with the remote disconnected, a wake where the remote connects within
    about 2 s is the remote's: the screen stays off. Any key or button, from anything,
    wakes it fully; without one the machine sleeps again when the remote lets go. A wake
    where the remote doesn't connect is from something else and wakes fully, as before.
  - Left as they are: the machine's power button and Steam's power menu (Steam suspends
    at once, and the remote can't wake the machine afterwards).
  - Rejected: dropping the remote from the machine's side to sleep sooner. It keeps
    calling for an unknown time (over 10 minutes on 2026-11-22), every call would wake
    the machine, and it can't be used while kept out.
- The redesign's first run on the machine (the shell deployed at 15:58:50, the remote
  connected then). The user came back after well over 30 minutes and found the machine
  awake. The shell's log and wake-log tell the story:
  - 16:08:51 the screen went off (idle); 16:27:16 the remote let go by itself; 16:28:51
    the shell suspended, "idle for 1800 s with the screen off, the remote not connected".
    The idle path, not Power: no Power press is in the log before 16:57.
  - 16:47:15.33 resumed (wake interrupt 9, the USB Bluetooth adapter's wake counter
    moved); the remote connected at 16:47:15.41, 80 ms after, and the shell took it as
    the remote's wake: screen kept off, waiting for the remote to let go. No key came,
    so the remote was moved, not pressed. The user didn't know of anyone touching it
    ("Maybe the remote got bumped?").
  - 16:57:18 Home: screen on, sleep called off. 16:57:33 Power: screen off, sleep asked
    for, waiting for the remote to let go.
  - So it worked as designed, and showed the design's cost: one bump (or a walk-by)
    after 18 minutes asleep kept the machine awake, screen off, for the remote's 30
    minutes.
- The evening after that, from the same logs. The user used the TV 17:02–17:10, then
  left the house and came back at 22:10:
  - 17:35:26 the remote let go; 17:40:32 the shell suspended (idle).
  - 18:07:57 a wake, the remote connected at once, no key: ready state. 18:37:54 the
    remote let go and the shell suspended at once ("asked for").
  - 19:07:30 the same again; 19:37:26 asleep again.
  - 22:10:55 the same, as the user came home.
  - The two wakes while the user was out came 32 and 30 minutes after the remote let go;
    the next sleep then lasted 2.5 hours. Someone was home: the user's wife was packing
    for a trip, "so I guess the table got bumped, or it just picked up the floor
    vibrating". So these were most likely the remote being moved, not calling by itself. Each one kept
    the machine awake for the remote's 30 minutes. Wake interrupts: 9 (ACPI) at 16:47,
    7 (`pinctrl_amd`) at 18:07 and 19:07, 1 (`i8042`) at 22:10; the USB Bluetooth
    adapter's wake counter (`1-5`) moved every time.
- **The screen blinks at every resume.** The user, coming home at 22:10: "the screen
  definitely blinked". The shell's log shows why: gamescope's input counter
  (`GAMESCOPE_INPUT_COUNTER`) moves once by itself 6 ms after the kernel resumes, before
  logind's `PrepareForSleep(false)` reaches the shell. The shell took it as input and
  turned the screen on; 3 to 150 ms later its resume handling turned it off again, and
  the TV lost and found the signal (gamescope logged DP-1 disconnected and back). So the
  open question from the redesign is answered: the input counter does move by itself at
  resume. Fixed: input counts for nothing between the shell's suspend and logind's word
  that it's back; that resume handling decides.

## Jellyfin stops answering the remote (2026-11-25)

- The user: Jellyfin took no more input from the remote. "Going back from a show screen
  was the last input that worked." Only Back and Home still did anything.
- The shell's log: 22:37:31 Jellyfin stopped playing; 22:37:43 and 22:37:55 Jellyfin's
  Back at its start screen handed the screen to the shell (`LeaveApp`), and each time the
  user opened Jellyfin again a second later. So Back still reached the page; the arrows
  and OK did nothing.
- The keys did reach the player: gamescope's focus (`GAMESCOPE_FOCUSED_WINDOW`) and X's
  keyboard focus (`xdotool getwindowfocus`) were both on its window, `0x340002c`.
- A screenshot (`gamescopectl screenshot`) showed Jellyfin's start page with no card
  highlighted. `xdotool key Down` to the window changed nothing; `xdotool key Tab` put the
  focus on the first card (Movies), and the remote worked from there.
- So the web page's focus was left on an element that isn't shown, most likely on the
  show page that Back had just left. In `--tv` the player turns the remote's arrows and OK
  into commands for jellyfin-web's input manager (`native/inputPlugin.js`), which moves
  the focus from the focused element; from one that isn't shown it finds nowhere to go.
  Back doesn't depend on the focus, so it kept working. Tab isn't one of the player's
  commands, so it went to the page as a plain key.
- Leaving to the shell and coming back didn't cause it: it started before the first
  `LeaveApp`, and coming back didn't fix it either.
- Worked around in the player (`apps/jellyfin-desktop/patches/focus-recovery.patch`,
  agreed with the user): when an arrow or OK arrives and the focused element isn't shown,
  that press focuses the first element on screen instead (in an open dialog first, the
  header last). Not while a video plays, where the arrows seek. Deployed; not yet tried, as
  the state can't be brought about at will.

## A Switch game's icon and name, from the game file (2026-11-26)

Research for the library of Switch games (`DEVELOPMENT.md`, Next, item 3): what it takes
for the shell to show a game's own icon and name, read from the game file as Eden and the
Switch do. Ring Fit Adventure first. Read only; no code yet. Sources: Eden v0.2.1's source
(`apps/eden/build/src`), switchbrew.org (pages XCI, Gamecard Format, NCA, RomFS, NACP,
Ticket), and the files on gabecube.

What a game file holds:

- **XCI** (a cartridge dump; `ringfit/ROM.xci`): a header (`HEAD` at 0x100) pointing to a
  root HFS0, a plain file list, not encrypted. Its partitions in Ring Fit: `update`
  (386 MB, the system update the card carries), `logo` (`NintendoLogo.png`,
  `StartupMovie.gif`: the same Nintendo logo on every card), `normal` (empty) and `secure`
  (3054 MB) with the game's five NCAs: 3.04 GB (the program), 13.7 MB, 1.3 MB, 202 kB and
  a 4 kB `.cnmt.nca` (the content list). Which one is the control NCA can't be told
  without the header key; by size most likely the 1.3 MB one.
- **NSP** (an installable package): a PFS0, the same kind of plain list, with the NCAs, the
  `.cnmt.nca` and, for titles that need one, a ticket (`.tik`) carrying the title key.
- **NCA**: its first 0xC00 bytes (the header) are AES-128-XTS with `header_key`, in sectors
  of 0x200 whose tweak is the sector number big-endian. The header gives the content type
  (Control is 2), the title id, the key generation, a rights id and the encrypted key area.
  Without a rights id (cartridge dumps) the section key is in the key area, decrypted with
  `key_area_key_application_NN` for the key generation; with one, it is the title key
  (from `title.keys` or the NSP's ticket) decrypted with `titlekek_NN`.
- **The control NCA** has one section: a RomFS, AES-CTR, under an IVFC hash tree (the data
  is at the last level). In it: `control.nacp` and `icon_<Language>.dat`, one JPEG of
  256×256 for each language the game has (`icon_AmericanEnglish.dat`,
  `icon_BritishEnglish.dat`, …).
- **`control.nacp`** (0x4000 bytes): per language the name (0x200) and the publisher
  (0x100), 16 languages; newer games may store them compressed (raw deflate, for 18 and
  more). Also the display version and the game's settings.
- So everything, even the title id and the name, needs the keys. The only art in the file
  is the square 256 px icon. The logos in the card's `logo` partition and the program's
  logo section are Nintendo's and the same for every game. Covers or banners would have to
  come from somewhere else.

How Eden does it:

- `core/loader/xci.cpp` and `nsp.cpp`: the loader takes the control NCA
  (`GetNCAByType(Control)`) and `PatchManager::ParseControlNCA` (`core/file_sys/
  patch_manager.cpp`) reads its RomFS, `control.nacp`, and the first `icon_<Language>.dat`
  in the order of preference of the language set in Eden (`language_index`). An installed
  update's control NCA takes the place of the game's own (`PatchRomFS`), so an update can
  change the name or the icon.
- The NCA itself: `core/file_sys/content_archive.cpp` and `fssystem/fssystem_nca_reader.cpp`;
  `core/file_sys/control_metadata.cpp` for the NACP (with zlib for the compressed names).
  NSP tickets go into the key manager as the package is opened (`submission_package.cpp`,
  `SetTicketKeys`).
- Keys: `user/keys/prod.keys` and `title.keys` (also `*_autogenerated`) in Eden's data
  folder (`core/crypto/key_manager.cpp`).
- Its cache (`yuzu/game/game_list_worker.cpp`): `user/cache/game_list/<TITLEID>.jpeg` and
  `<TITLEID>.appname.txt`, but only for games installed into its NAND or SD card. Game
  files found in a game folder (our case) are read anew every time and never cached. On
  gabecube `user/cache` holds only `launched.json`: our Eden starts the game directly and
  never shows its game list.
- Eden v0.2.1 takes `nso nro nca xci nsp kip`; nothing about NSZ or XCZ in its source.

On gabecube:

- Game: `~/Games/Emulators/Switch/ringfit/ROM.xci`, title id `01002FF008C24000` (from
  Eden's `user/cache/launched.json` and `user/load/`).
- Keys: `~/apps/eden/user/keys/{prod,title}.keys`, the same files as
  `~/Games/Emulators/Switch/keys/22.5.0/` (`cmp`). `prod.keys` has `header_key`, 22 each
  of `key_area_key_application_NN`, `titlekek_NN` and `master_key_NN`, and `sd_seed`
  (names counted, values not read).
- `~/Games/Emulators/Switch/sdcard/Nintendo` (43 GB) is a real Switch's SD card: 203
  entries under `Contents/registered`, saves, album. That content is encrypted for the
  console it came from (needs `sd_seed`); Eden doesn't use it (its own `user/sdmc` is
  52 kB) and it wasn't looked into.
- No hactool, hactoolnet or nstool. Python 3 without any AES module. OpenSSL 3.6.5
  (`libcrypto.so.3`) and zlib are in SteamOS, and with their headers in the toolchain image.

Ways for the shell, weighed:

- **Eden's cache**: only for installed games, and only filled when Eden's own game list
  has run. Not usable for game files in folders.
- **A small program from Eden's code** (GPL-3, a program of its own; the shell runs it and
  reads the files it writes): for example a mode of our Eden build, `eden
  --tv-game-info <file> <folder>`, that opens the file with Eden's loader and writes the
  icon and the name without opening a window. Same result as Eden, updates included. It
  needs a `Core::System` and Eden's settings (for the language) to start, so a patch into
  Eden's `main` before the window exists; a second, smaller binary linking Eden's `core`
  would duplicate most of the 41 MB. Keys: where Eden finds them.
- **hactool, hactoolnet or nstool**: none on SteamOS; each would be built in a toolchain
  image and kept under `~/apps`. They work in steps through files: the control NCA out
  of the XCI or NSP, then its RomFS out, then reading the NACP. hactool unpacks only whole
  XCI partitions (3 GB for `secure`); nstool can take a single file; hactoolnet needs
  .NET. Keys passed with `-k ~/apps/eden/user/keys/prod.keys`. Another program to build,
  keep and parse the output of, for one small job.
- **Our own reader** in the shell: XCI and NSP lists, the NCA header and key area, AES-CTR
  for the RomFS, the RomFS file table, the NACP. Written from switchbrew's descriptions
  (nothing from Eden), with OpenSSL's libcrypto for AES (XTS with the big-endian sector
  number as the tweak, ECB, CTR) and zlib for compressed names. About as much code as one
  of the shell's smaller parts; reads a few MB per game once, then the shell keeps the
  icon and name in a cache of its own. Keys read from Eden's `user/keys`, in memory only.
  Not covered: updates and personalized tickets (a ticket made for one console).

### Decided: our own reader (2026-11-26)

The user: "We may exchange Eden for something else in the future. They could make some
mistake and the project could disappear just like the ones before. So, let's build it on
our side." The shell reads the game files itself; the library doesn't depend on Eden, its
code or its folders.

The same day the user chose square tiles for Switch games, fitting the icon, over the icon
centred on a 2:3 cover tile like Steam's. And the places: games are every `.xci` and
`.nsp` under `~/Games/Emulators/Switch/`, keys come from the newest version folder in
`~/Games/Emulators/Switch/keys/`, not from Eden's `user/keys`.

### The reader reads Ring Fit (2026-11-27)

The shell's own reader (`shell/switch/format/`) is written: XCI and NSP file lists, the NCA
header (XTS with `header_key`), the control NCA's key (key area or title key), its RomFS
under the IVFC tree (AES-CTR), `control.nacp` and the icon. `switch-gameinfo`, copied to a
temporary folder on gabecube and run on `ringfit/ROM.xci`, printed on its first run:

```
title id:  01002FF008C24000
name:      Ring Fit Adventure
publisher: Nintendo
version:   1.0.0
icon:      92470 bytes
```

The icon is a 256×256 baseline JPEG (Exif, "Nintendo AuthoringTool"), the game's box art.
The whole read took 9 ms: it reads the XCI's header, the root and secure lists, the headers
of the NCAs up to the control one, and a few kB of its RomFS, nothing of the 3 GB program.

Details that switchbrew's NCA page leaves open and that this run settled: the AES-CTR
counter's upper half is the section header's u64 at 0x140 (generation and secure value,
little-endian there) written big-endian, its lower half the offset in the NCA (not in the
section) divided by 16, big-endian; and the key area's third key (index 2) is the CTR key.
Ring Fit's control NCA has no rights id, so the key area path is what ran.

Not tried, because Ring Fit is the only game file on the machine: NSPs, title keys from
`title.keys` or an NSP's ticket, and the compressed titles of 21.0.0 (the NACP page says
"Deflate" without saying whether with a zlib header; the reader tries both).

### One tile with its icon (2026-11-27)

The library went on the TV: `SwitchLibrary` found `ringfit/ROM.xci`, read it on its first
look and cached it, and the Games place showed Ring Fit's icon in a square tile above the
Steam games. The user, after seeing it: "I think we need to rethink this. We got the icon.
That's cool. But maybe it's just fine to put it as the app icon on the existing tile." And:
"it actually kinda broke the navigation in the Steam part of the UI. So, let's keep things
simple."

Decided: Ring Fit's tile on Home shows the game's icon where the other apps have their
logos (`SwitchGame`, one file in, name and icon out); the Games place is Steam's alone
again. The list model, the square Switch tiles, the two-group Games place and the
`eden@.service` template were taken out; the reader and the cache stayed. A library of
Switch games waits until there are more games than Ring Fit, and its place is open.

## Rumble from the game (2026-11-26, late)

The Joy-Cons rumble when a game in Eden asks for it; Ring Fit first. Both ends were ours
already, with a `Rumble` message in the emulator protocol that neither side acted on.

Where Eden has the values: every way a game sets vibration (`SendVibrationValue`, the
vibration devices' activate and unmount, the GameCube and N64 commands) ends in
`EmulatedController::SetVibration(DeviceIndex, VibrationValue)`, after the game's master
volume is applied: a low and a high band, each an amplitude from 0 to 1 and a frequency in
Hz, per Joy-Con (`DeviceIndex` Left or Right; a Pro Controller has one actuator in each
grip). The message carried the bands but not which of a Pro Controller's two: it got a
`motor` byte, and the protocol is version 2.

Facts used for the Joy-Con's side (sources read, nothing copied):

- dekuNukem's `rumble_data_table.md` and `bluetooth_hid_notes.md`: four bytes per
  actuator, left Joy-Con first, in output reports 0x10 (rumble alone) and 0x01 (rumble and
  a subcommand); frequency as `round(log2(f/10)·32)`, high band 81.75 to 1252.57 Hz, low
  band 40.875 to 626.28 Hz; amplitude in two pieces (above 0.23 and above 0.12), the
  lowest piece "TBD". It is fitted here as `round(4·log2(120·a))` (the table's steps are
  2^(1/4) apart): checked against the table it is exact at 0, at 1 and at the frequency
  ends, and one step off only at the table's own boundary points (0.117, 0.23). Above
  amplitude 1: "they can damage the linear actuators".
- SDL (`SDL_hidapi_switch.c`): rumble written at most every 30 ms ("If you send commands
  more frequently than this, you can turn off the controller in Bluetooth mode"), and a
  running rumble written again every 50 ms to keep the motors running. It enables
  vibration with subcommand 0x48.
- Eden's own Joy-Con driver: a single Joy-Con gets the same four bytes in both halves; both
  bands are scaled down when their sum is over 1 (they drive one actuator, so the sum is
  its swing); one value is written after each report read, never refreshed.
- None of these describes how the Switch packs several samples into one block to get
  vibration at 200 a second through slower reports.

Decided and built:

- The service writes in step with the Joy-Con's reports, at least 30 ms apart, and again
  at 40 ms while it vibrates (the third report). Between writes each band keeps the
  strongest value since the last write, so a pulse shorter than that is still felt.
- Subcommands carried "no vibration" in their rumble bytes, which would have cut a rumble
  at every ring lookup or light change: they carry the current rumble now, and count as a
  write.
- Subcommand 0x48 goes out when a Joy-Con is opened.
- Eden passes every new value straight on; its vibration settings and its filter of values
  within 15 ms of each other are bypassed, the service sets the pace.
- Stops: the game's zero; the emulator disconnecting; `Playing` off (Home, a parked game);
  the Joy-Con going quiet; its unit ended. No timeout: Eden leaves out repeated values, so
  a timeout would also cut a steady rumble a game asked for.

Tried with `tools/emulator-client.py rumble` (a test pattern sent 200 times a second) on a
pair and the Pro Controller: low band, high band, both, 10 ms pulses and a sweep all felt;
the Pro Controller's left and right grip alone "quite subtle" (one shell carries both).
During it the reports stayed at 67 to 74 a second, no write failed and nothing went quiet.
`hold` (left on, then disconnecting): stopped 9 ms after the connection ended.

Ring Fit: "Rumble seems to be working. Not sure if the same, but definitely working." 70
rumbles in a few minutes, all on the right Joy-Con (in the ring), none on the leg: 86 ms
typically, 71 ms to 1.9 s; none left on. How often the game sends values wasn't measured
(the service logs a rumble's start and end only), so whether its texture is lost at a
write every 30 ms is open.

Seen along the way:

- After the service was restarted for the deploy, the Pro Controller (a unit as soon as it
  connects) became player 1 before the Joy-Cons' L+R, and Ring Fit asked for the ring on
  the Pro Controller. Units that survive a restart (`controllers/DEVELOPMENT.md`, Next)
  would avoid it.
- Trading players 1 and 2 in the shell while Ring Fit was parked made it worse: carrying
  on, the game didn't ask for the ring again on the Joy-Con, and after a restart of the
  game its controller check wouldn't pass until the Pro Controller was switched off.
  Everything off and only the Joy-Cons woken got it going. Open.
- "write failed: No such device" for a Joy-Con as it was switched off: a write landing as
  its node went. Harmless.

### Rumble wears down the Joy-Cons' link (2026-11-27, night)

Played longer, the Joy-Cons lost their connection and Ring Fit's character stopped now
and then. Measured with throwaway scripts on the emulator socket (lost reports from
`Describe`, per phase of 15 to 30 s, Joy-Cons held still) and, in the service, a debug
line per rumble and a pacing read from a file at run time (both temporary).

- What Ring Fit sends: a value every 5 ms during a rumble (200 a second), the amplitude
  changing from one to the next (low band up to 1.0 at 129 to 241 Hz, high band up to 1.0
  at 258 to 410 Hz), rumbles of 70 ms to 2 s. With a write every 30 ms the Joy-Con got
  about every sixth value, which may be why it felt "not sure if the same".
- Rumble writes cost reports. Soundbar on: no rumble 0 to 8 lost per Joy-Con in 20 to 30 s;
  rumble at the service's pace (a write every 30 to 40 ms) 76 and 86; writes of "no
  vibration" at the same rate 110 and 127, so the writes and not the vibration. Both
  Joy-Cons dropped within seconds after each such phase ("disconnect reason: Unknown").
- While written to, a Joy-Con sends more reports than its 67 a second (77 to 93), and
  goes on doing so for a while after the writes stop; its reports then arrive in
  bunches.
- The soundbar (Philips HTL3310) is on the same Bluetooth adapter as the Joy-Cons, playing
  over A2DP whenever it is on (the shell's stream is always running). It was on from
  23:18 to 23:56 and from 00:19 on. With it on, the links were worse: in one run hundreds
  of reports were lost with no rumble written at all, starting when it connected. The
  Chromecast remote is on the adapter too (LE). Wi-Fi is on 5 GHz.
- With the soundbar off it still happened: writes every 60 ms (unsynced) lost 34 and 27
  reports and the right Joy-Con dropped; writes right after a report, at most every 60 ms
  (about 13 a second), lost 6 to 32, and one Joy-Con ended the connection itself
  ("Connection terminated by remote", what a switch-off looks like) or, in the next run,
  kept sending 90 reports a second in bunches after the writes stopped and dropped 20 s
  later.
- The kernel's `hid_nintendo` (read for facts): every output on Bluetooth at least 60 ms
  after the last, only after an input report, 4 ms later, and only when the last three
  reports came 8 to 17 ms apart ("Sending subcommands and/or rumble data at too high a rate
  can cause bluetooth controller disconnections"); "off" sent 5 times; a rumble is sent
  only while the report's vibrator byte is set. Copied as a pacing here: the cadence
  check never passed, because the reports reach the service two at a time every 30 ms
  (gaps 30, 0, 30) once a link has been written to, and stay that way across restarts of
  the service (the connection lives on). Without the check, see above. The vibrator byte
  (report byte 12) was set in every report, with or without rumble (`b0`, `0b`, `a0`,
  `09`), so it gates nothing here.
- Open: why this adapter (Valve 28de:1401) and these Joy-Cons can't take writes that SDL,
  the kernel and Eden send at similar or higher rates. Next: a Bluetooth trace (`btmon`)
  of a run.

Found with `btmon` (run as root by the user; `btmon -r` reads the file without root): the
Joy-Cons keep their links in sniff mode with a 15 ms interval, and for every packet the
computer sends them, the kernel's Bluetooth stack first sends "Exit Sniff Mode"; the link
goes Active, and some 20 ms later the Joy-Con asks for sniff again:

    00:43:17.751  Mode Change → Sniff 15 ms
    00:43:17.752  < Exit Sniff Mode (a write waiting)
    00:43:17.772  Mode Change → Active
    00:43:17.789  Mode Change → Sniff 15 ms
    00:43:17.798  < Exit Sniff Mode

In a minute with rumble every 60 ms: 212 sniff exits and 458 mode changes on the two
links; the left Joy-Con dropped 13 s after the writes stopped. That flapping is the lost
reports, the bunches, the pairs 30 ms apart and the drops. (The soundbar's A2DP on the
same adapter makes everything worse, but isn't the cause.)

With the Joy-Cons' link policy set to refuse sniff (`hcitool lp <address> RSWITCH`, as
root, for the connection only): the first write took each link Active, and it stayed
Active. 2 mode changes in the whole run, and rumble at the original pace (a write every
30 ms, refreshed at 40 ms) lost 0 to 4 reports per 20 s per Joy-Con, in no rumble, rumble
and after, with no drop.

Active, a Joy-Con sends 89 reports a second, not 67. Its timer (report byte 1) still
ticks every 5 ms: it moves 2 per report 69 times a second and 3 per report 23 times
(207 ticks). The three readings in a report are never byte for byte the previous report's
last, so they are three fresh readings spread over the 10 or 15 ms the report covers, not
5 ms apart. The service takes every report as three readings 5 ms apart, so its motion
clock ran 1.33 times too fast (6.66 s of readings in 4.98 s): Eden would integrate a third
too much rotation.

Decided with the user: the service itself refuses sniff, over a raw HCI socket (the unit
grants `CAP_NET_RAW`), "while we want to use rumble": a game being played is one such
time, haptics in the shell may be another later. Not `hcitool` from a udev rule
(deprecated, may go in an update). The user: the motors surely use more power than the
radio's mode; and wanting rumble could be a lease, kept for some seconds after each
rumble asked for (next, `controllers/DEVELOPMENT.md`). Motion now takes the readings'
times from the timer (a report's three readings spread over its ticks).

Tried, soundbar off:

- Sniff mode (nobody wants rumble): 67 reports a second, motion clock ×1.00 (1.005,
  0.993 over 5 s).
- A test client saying it plays: "is kept active (sniff mode refused)" for both, 89
  reports a second, motion clock ×1.00 (1.001, 0.999); half a second after it left, "may
  sleep again" and back to 67 a second, with no reconnect.
- Refusing sniff only takes effect at the next packet the computer sends: with nothing
  written, a Joy-Con stays asleep (one run showed 67 a second for the left one).
- Turned once round by hand, face up on a table, about z: 321 and 359 degrees asleep, 360
  awake. By hand it varies by tens of degrees, but the old timing would have shown about
  470 awake.
- Once the adapter reset itself: "hci0: command tx timeout", "Resetting usb device", all
  links dropped at once (Joy-Cons and remote), the first such reset in the journal. 5 s
  after sniff was allowed again, while the service asked the right Joy-Con's rail once a
  second (a probe: it lay on its side), each ask a packet that woke its sleeping link.
  Whether the link policy had a part isn't known; to watch.

Ring Fit with the soundbar on again (it was switched on just before): the links were kept
awake ("Eden is playing", "kept active"), and still the left Joy-Con lost 556 reports and
dropped after about a minute and a half, the right one lost 2664 since it connected; 34
rumbles meanwhile. The clean test above was with the soundbar off, so this doesn't say
whether the soundbar's audio stream or the play (the Joy-Cons in the ring and on a leg,
held, moving) is to blame. Switching the soundbar off froze Eden (it seems not to cope
with its audio device going away). The user is changing the audio setup; Ring Fit is to
be tried again without Bluetooth audio.

The next round (01:38) was spoiled by a bug: Joy-Cons that connected after Eden already
said it was playing weren't kept awake (the emulator server hears of a Joy-Con before
`main.cpp` connects its request to `Bluetooth`, so the first request was lost); their
links flapped again and the right one dropped. Fixed: `main.cpp` also applies the state a
Joy-Con already has.

On the table, links awake, the right Joy-Con in the Ring-Con, 20 s phases: ring read, no
rumble / rumble / no rumble lost 3/0, 3/0, 2/0 (left/right); ring not read 2/0, 7/0, 5/0.
Reading the ring with rumble is fine once the link stays awake.

Ring Fit, soundbar off (sound over HDMI), the fix deployed: a whole level played, from
01:47 to about 02:00, 254 rumbles, no drop, no Joy-Con quiet, no adapter reset. Lost
reports in that time: left (on the leg) 795, right (in the ring) 1317, about 1.5 and 2.5 %
at 89 reports a second; the sessions of 2026-11-23, before rumble and asleep, lost 760 to
1470 on the left. So with the soundbar's Bluetooth audio off, rumble works in Ring Fit.
With it on, the Joy-Cons still dropped (above); not tried again since the fix.

Seen in passing: on the screen after a level, the right Joy-Con's stick doesn't move
through the menu, the left one's does; the user says the menu is odd on a Switch too.

The user on the rumble in Ring Fit: "Rumble feels fine." The soundbar moves to the new TV
over HDMI ARC (2026-11-27), so Bluetooth audio leaves the adapter; the Joy-Cons with
Bluetooth audio on are to be tested again later.

## HDMI sound through the TV (2026-11-27)

The LG OLED G6 is connected on HDMI (`HDMI-A-1`, the DisplayPort monitor is gone), the
soundbar on the TV's ARC port. The machine had no HDMI sound: PipeWire played to "Dummy
Output", the HDMI card's profile was "off" and every HDMI port "not available".

- The machine side was fine: the connector connected, the HDA ATI HDMI card present and
  bound to amdgpu.
- No ELD on any of the card's four pins (`/proc/asound/card0/eld#0.*`: `monitor_present
  0`, `eld_valid 0`), so the sound driver never heard of a monitor.
- The cause was the TV's EDID (`/sys/class/drm/card0-HDMI-A-1/edid`, name "LG TV SSCR2"):
  its CTA block sets "basic audio support" but its Audio Data Block is empty (`20`, tag 1
  with length 0), no formats at all. amdgpu gives no ELD for a sink without audio formats.
- The TV's sound settings (audio input and output) were bitstream and pass-through. The
  user set both to PCM; the EDID then lists Linear PCM, 2 channels, 32–192 kHz, 16–24
  bits, the ELD is valid with one format, and PipeWire switched to "HDMI / DisplayPort
  Digital Stereo (HDMI)" by itself. Nothing changed on the machine.
- *Inferred:* in pass-through, the TV fills the audio block with what the ARC device
  takes, and it hadn't learnt the soundbar's formats (HDMI-CEC/SIMPLINK). Not tested.
- Seen in passing: the EDID's video block goes up to 4K30 and 1080p120, no 4K60 or
  4K120. LG offers more only with "HDMI Ultra HD Deep Colour" on for that input.

The volume, the same day. The remote's volume buttons change the soundbar's volume, but
the shell's indicator stays at 100 %. The remote sends no IR at all (the user); its
buttons reach only the machine, over Bluetooth.

- SteamOS has the path: `cecd` (D-Bus `com.steampowered.CecDaemon1`, owns `/dev/cec0`)
  and `cec-audio-control` (user service, started 11:52 when the TV came up). The latter
  serves PipeWire's `org.pipewire.ExternalVolume` over varlink for route `hdmi-output-0`:
  PipeWire hands the HDMI output's volume and mute to it, and it sends them over CEC to
  the audio system (logical address 5, the soundbar behind the TV's ARC).
- So the HDMI route has no volume of its own in PipeWire (`volumeStep` FLT_MAX,
  `volumeControlFlags` set), the sink stays at 1.0 (`wpctl set-volume 0.9` leaves it at
  1.00), and WirePlumber logs "spa.alsa: Failed to write volume: Invalid argument" at
  each press.
- The level can't be read: `cec-audio-control` logs "Can read: false, Volume: 0, Mute:
  true" at start, and cecd's `GetAudioStatus` times out for address 5 and for the TV (0).
  The soundbar (or the TV in between) doesn't answer Give Audio Status. Mute is a toggle
  the machine can't check either.
- cecd also wakes the TV over CEC (`WakeTv` and `SuspendTv` true): "TV did not respond
  to wake immediately" several times at 11:52–11:53.

Deeper, the same day:

- The bus (`cec-ctl --show-topology`; the adapter is `cros-ec-cec`, the machine is
  3.0.0.0, Playback Device 1): the TV `OLED55G64L` (LG, CEC 1.4) and the soundbar
  `HTL3310` at 2.0.0.0, Audio System (CEC 1.4, vendor 0x525352). The soundbar answers
  Give System Audio Mode Status in 50 ms ("on"), its name and power.
- Give Audio Status (0x71) to the soundbar, and to the TV: acknowledged, never answered,
  not even late (cecd's `ReceivedMessage` signal watched for 12 s; only the TV's own
  broadcasts arrive). Volume Up and Down sent to the soundbar change its volume, but it
  sends no Report Audio Status after them either. *Inferred:* it reports its level only
  to the TV, if at all. The adapter has no Monitor All, so messages to the TV can't be
  seen.
- `cec-audio-control`'s capabilities (`GetCapabilities` over varlink): `writeVolumeRelative`
  and `writeMuteToggle` only; no reading, no absolute volume, no `writeMuteValue`.
- Mute: the shell sets the sink's mute through libpulse. PipeWire turns that into a mute
  value, which the service doesn't take, so nothing is sent and the mute flips back (the
  "blink" in the shell). PipeWire's own device command (`pw-cli send-command 42
  VolumeControl '{ "muteToggle": true }'`) didn't reach the service either. Calling the
  service's `WriteMuteToggle` directly makes cecd send Mute to the soundbar, and the
  soundbar mutes (the user); a second call unmutes it.
- The external volume code isn't in PipeWire's upstream source (the GitHub mirror,
  2026-11-27): it is SteamOS's own (`pipewire 1:1.6.8-1.7`, `cec-audio-control 0.1.0-7`,
  `cecd 0.3.0-2`).
- The TV shows no number either: at a volume press it shows + or − and an icon, which
  turns into a mute icon when the volume gets very low (the user). *Inferred:* the TV
  hears something of the soundbar's level, but nobody shows a number. That is with the
  LG remote: with the machine's remote (volume over CEC from the machine), the TV shows
  nothing at all.
- With the TV's audio input on bitstream and its output on auto (12:37): the EDID's audio
  block is empty again and HDMI sound gone, and Give Audio Status to the soundbar and the
  TV still goes unanswered, as do the volume presses. So the audio setting doesn't decide
  whether the soundbar reports its level.
- Input back on PCM, output left on auto: the audio block lists Linear PCM again and HDMI
  sound is back. So the TV's audio *input* setting decides what it offers the machine.
- The TV's "Universal Control Settings" (HDMI 2, Sound Bar, pick a manufacturer) teaches
  the LG remote IR codes for the soundbar. Not used.

Decision: volume by infrared to the TV, not over CEC from the machine. The user's idea:
with CEC from the machine the TV shows nothing, and the shell would need to take the
volume keys from everywhere to show anything itself.

- `system/remote-ir.py` writes the codes over the remote's IR programming service (see
  "IR programming service", 2026-11-22): LG's NEC codes, address 0x04, `0x20DF40BF`
  volume up, `0x20DFC03F` down, `0x20DF906F` mute; 38 kHz, 33 % duty. Volume as type 3
  (the frame, then NEC's repeat frame while held, each filling 108 ms), Mute as type 1
  (once per press). Loaded 13:10.
- The TV changes the soundbar's volume and shows its + or − and mute indicator (the
  user). No level there either: the soundbar seems not to report one at all.
- The buttons no longer reach the machine over Bluetooth: no volume call to cecd in the
  10 minutes after 13:10 while the user pressed volume and Mute. So the keys with a code
  go out as IR only (Suppress left empty).
- A shell change that sent its Mute through `cec-audio-control`'s `WriteMuteToggle`
  itself was built but dropped unused: Mute no longer reaches the machine.
- Not checked: whether the codes survive a battery change or a new pairing (they are in
  the remote's flash, by the reference firmware).
- Mute pressed three times in a row opens a TV menu over the picture ("Select a menu
  item": model, software version webOS26 43.21.98, Reset, Auto Tuning, Set-Top Box Power,
  Auto Power Sync, Show LG logo, No Signal Image). It is the TV's own reaction to three
  mutes, which LG's remote would trigger the same way. Left as it is.
- Tried instead: Mute as the soundbar's own IR mute, so the TV wouldn't see it. No code for
  the HTL3310 is published. Philips soundbars in the Flipper IR database
  (Lucaslhm/Flipper-IRDB) all use RC6 mode 0, Mute command 0x0D: address 0x10 (HTL2163,
  TAB5105, the HTS8010S's volume and mute), 0x20 (HTL2060). Sent as RC6 at 36 kHz, one
  frame per press and as two frames alternating the toggle bit; then three frames per
  press at addresses 0x20, 0x15, 0x11 on Mute and 0x04, 0x05, 0x14 on Input. The remote
  blinks in a phone camera, the soundbar reacts to none of them (13:42–13:45). Not known
  whether the encoding is right: no device here is known to take RC6. The machine has no
  IR receiver (`/sys/class/rc` only has CEC) to read the soundbar's own remote. LG's Mute
  loaded back at 13:45.

A click at the start of sounds, the same day: Steam's UI sounds have a short impulse at
their start that isn't part of them (first heard as "eats the first fraction of a second").

- PipeWire only allows 48 kHz (`clock.allowed-rates = [ 48000 ]`), so no rate switch.
- SteamOS's own settings already keep the HDMI output running between sounds
  (`node.pause-on-idle = false`, `session.suspend-timeout-seconds = 3600`); setting them
  again in a WirePlumber rule changed nothing. Adding `dither.noise = 2` (never exact
  digital silence) didn't help either. Both removed again.
- Short beeps played from the machine (`pw-play`, 0.25 s) came through.
- With the TV's own speakers in place of the soundbar, no click (the user, though the TV
  speakers are faint). So it happens between the TV and the soundbar, or in the soundbar.
- Still there after rebooting everything.
- The `dither.noise = 2` above proved nothing: PipeWire counts it in steps of the output
  format (here s32), and HDMI carries 24 bits at most, so it was cut off. Tried again with
  16 (the maximum, about −96 dB), the output running with Steam's stream: still clicks.
  So the soundbar doesn't click for coming out of digital silence. Removed again.
- With the TV's own speakers the TV also shows its volume level (the user). So the missing
  level, like the click, belongs to the soundbar (HTL3310).
- No firmware for it: Philips's support page lists it as discontinued, with no software
  section. Decision (the user): replace it with an LG soundbar; an LG NS90 is ordered.
- Two other suspects: the TV's audio *output* went from PCM to Auto at 12:37 (for the
  bitstream test) and stayed there, and the clicks were reported after that; set back to
  PCM, the clicks stay. And static, not tested: the user got shocks from everything that
  day (a sofa cover off), and the soundbar took one at some point.
- Steam's UI sounds played with `pw-play` (navigation, OK, tab, toggles, bumper, modal;
  normal and at full scale; at 100 ms and at 256 samples of latency): no click.
- A recording of the HDMI output's monitor while moving through Steam's menus: Steam's
  stream ("Chromium", 512/48000, the same quantum as the rest) plays its navigation sound,
  `steamui/sounds/deck_ui_misc_10.wav` (correlation 1.0), exactly as stored, nothing
  added. The file has a 2 ms tick at its start (−31 dB, 1–3 ms), then near silence until
  20 ms, but the click isn't that: played on its own, with or without the tick, no click.
- The user: moving through Steam's menus without a break, no clicks; after a pause, the
  first sound clicks.
- With a 20 Hz tone at −50 dBFS playing all the time (inaudible), no clicks after pauses
  either. So the soundbar (or the TV's ARC output) goes quiet on silence and clicks when
  sound starts again; −96 dB of dither is below whatever it listens for.
- Decision: `system/soundbar-keepalive`, a user service playing that tone all the time
  (pw-cat, stream "soundbar-keepalive", role Notification), until the LG NS90 replaces the
  soundbar; then to be tried without it first. Installed 16:48. Not checked yet: whether
  a stream playing all the time keeps the machine from sleeping.

### The keep-alive doesn't keep the machine awake (2026-11-27)

Left idle from 16:53 with the keep-alive playing:

- 16:58:41 screensaver; 17:03:41 screen off, the shell sends the TV to standby. With the
  TV in standby the HDMI sink is gone and PipeWire falls back to "Dummy Output"
  (`auto_null`), so the keep-alive plays into nothing.
- 17:23:41 sleep (the remote had let go long before); the shell doesn't count the
  keep-alive as music playing.
- 18:16:29 the remote woke the machine, screen kept off; Home a second later turned the
  screen and the TV on. The HDMI sink came back and the keep-alive is linked to it again
  by itself.
- Steam's "Turn on TV when resuming from sleep" is now off too (`wake_tv = false`).

## The TV off with the screen (2026-11-27)

The power menu's Turn off screen (the shell's ScreenOff, DPMS off) leaves the TV on,
showing "No Signal" with LG's animation. The user: no signal should mean off.

- 15:04:20, cecd's D-Bus `CecDevice1.Standby(0)` (Standby to the TV): the TV went off,
  and 0.6 s later cecd asked logind to suspend the machine ("suspend requested from client
  PID 2787 ('cecd')"). The machine slept until 15:06:00 (woken by the power button: wake
  counter `serio0`). At the resume cecd tried to wake the TV ("TV did not respond to wake
  immediately").
- *Inferred:* the TV answered by sending Standby to all (LG's "Auto Power Sync" is on in
  its menu), and cecd, with `allow_standby = true`, put the machine to sleep for it.
- cecd's settings come from SteamOS Manager (`~/.config/cecd/config.d/99-steamos-manager.toml`:
  `wake_tv`, `suspend_tv`, `uinput`, `allow_standby`, all true), which follows Steam's
  HDMI-CEC setting (`SteamOSManager1.HdmiCec1.HdmiCecState` = 3).
- The user switched off in Steam (Settings, Power, HDMI CEC): "Enable remote control
  input", "Resume from sleep when turning on the TV", "Sleep when turning off the TV".
  The file then has `uinput = false`, `allow_standby = false`. The TV is to be just a
  screen; the LG remote only for when it does something by itself.
- 15:13:03, `Standby(0)` again: TV and soundbar report `standby` (Give Device Power
  Status), the machine stays awake. `CecDevice1.Wake()`: the TV reports `on` within 2 s
  and shows the machine (cecd still logs "TV did not respond to wake immediately").
- Decision: the TV follows the shell's screen. TvPower in the shell sends Standby when
  the screen sleeps and Wake when it wakes, and wakes the TV again after a resume with the
  screen on. "Turn on TV when resuming from sleep" has to be off too, or cecd lights the TV
  at a resume where the shell keeps the screen off (the remote's ready state).
- Deployed 15:48: the power menu's Turn off screen sends TV and soundbar to standby, a key
  brings them back with the shell (the user: "it works"). "Turn on TV when resuming from
  sleep" was still on at that point (`wake_tv = true`).

## A SteamOS update (2026-11-27)

Before it, at 3.9.5 (build 20261023.100), kernel 7.2.7-valve2-2-neptune-72: Qt 6.11.1
(base 6.11.1-1, declarative 6.11.1-3, webengine 6.11.1-4, multimedia 6.11.1-1), pipewire
1:1.6.8-1.7, wireplumber 0.5.18-1.2, cecd 0.3.0-2, cec-audio-control 0.1.0-7, gamescope
3.16.30.1-2, bluez 5.87-2.4. Keep-list in `/etc/atomic-update.conf.d/`: tv-controllers,
tv-remote, tv-wake-log-keep.

It was Steam's own client update, not SteamOS: Steam restarted itself at 16:51, SteamOS
stayed 3.9.5 and the machine didn't reboot. Afterwards the shell, the controller service,
the keep-alive, the wake log and the watchdog all running, and cecd's settings as the user
set them (`uinput = false`, `allow_standby = false`).

## YouTube moves out of the shell (2026-11-28)

The shell restarts with every deploy and YouTube restarted with it. Decided:

- A generic web app program (`apps/webapp`), with YouTube as its first site: a folder with a
  description (address, user agent, scripts) and page scripts. Chosen over a module per site
  built into the program, since a site is then added without building anything, a step
  towards apps described outside the shell. YouTube's own parts are already JavaScript run
  in the page; SponsorBlock's request moves into the page script too.
- The program and a site's scripts talk through functions the program calls in the page
  (`webapp.player()`, `webapp.back()`), as the shell does today with `runJavaScript`. Not
  QWebChannel: the player has to be read in the page's own world, where the page would see a
  channel and could call the program through it.
- When left with nothing playing it stays loaded and frozen, as today, with a per-app "When
  left" setting in the shell to close it after a while.
- What plays goes to the shell over MPRIS, with our own metadata keys for music and cover
  only; the shell's `ManagedApp` reads it for every app.
- The settings stay in the shell's Settings; the shell writes them to a file per app that the
  program watches (works without the shell running).
- Code both programs use (the controller as keys) goes in a shared folder, `shared/`.

Scaffold in place; not checked yet: whether Qt WebEngine registers an MPRIS player for a page
by itself.

### Qt WebEngine's own MPRIS player (2026-11-28)

It does: the shell's process owns `org.mpris.MediaPlayer2.chromium.instance3904` (3904 its
PID), `Identity` "tvshell" (the application name), no introspection data.

- Nothing playing: `Stopped`, empty metadata, `CanPlay` and `CanPause` false.
- A music track playing in YouTube: `Playing`, `xesam:title` and `xesam:artist` as YouTube
  shows them, `mpris:artUrl` (a file in `/tmp`), `mpris:length`, `Position`, `CanSeek`,
  `CanGoNext`, `CanGoPrevious` true.
- `Pause` paused the video (status `Paused`, and the shell's own reading of the page saw it
  stop), `Play` played it again.
- No music mark, which MPRIS has no key for.

So the web app's own MPRIS player is dropped: only whether it is music (and cover only) goes
to the shell on a small interface of the web app's own (`apps/webapp/DEVELOPMENT.md`,
Playing). The shell finds a web app's player by the prefix and by its owner's process being
in the app's unit.

### Building it (2026-11-28)

- YouTube's TV page sends `connect-src` in its Content-Security-Policy, a long list of
  Google's and ad servers without sponsor.ajay.app. A script in the program's own world is
  held to the page's rules too, so SponsorBlock can't be asked from the page. Its server
  sends `Access-Control-Allow-Origin: *`, but that doesn't help against the page's own
  rules. So the program fetches for the page, only for prefixes in `site.json`, over a Qt
  WebChannel placed in the program's world (`webChannelWorld`), where the page can't see
  it. QWebChannel was rejected earlier for the hooks that read YouTube's player; those stay
  with `runJavaScript` in the page's world.
- Qt WebChannel is on SteamOS (`qt6-webchannel` 6.11.1-1) and in the toolchain image.
- In QML a C++ property marked `SCRIPTABLE false` isn't there at all: the plan of two
  property names on one object (lowercase for QML, capitalised for D-Bus with
  `ExportScriptableProperties`) failed with "Property 'music' does not exist". The D-Bus
  names went to a `QDBusAbstractAdaptor` instead.
- In the toolchain image a program started without a display printed nothing: Qt logs to
  the journal when stderr isn't a terminal. `QT_FORCE_STDERR_LOGGING=1` shows it.
- The first deploy came during screen off. The new shell started thinking the screen was
  on, so it sent nothing, and gamescope kept the screen asleep and the TV stayed in
  standby; Home changed nothing either. Woken by hand (`gamescopectl
  drm_sleep_external_screen 0`, cecd `Wake`). The shell now says screen on and wakes the TV
  once when it starts.
- Leaving YouTube didn't pause "Microsoft has admitted defeat", and the top bar showed it:
  the web app counted it as music. Its mark is `MUSIC_VIDEO_TYPE_PODCAST_EPISODE`: YouTube
  files podcasts under the same field as songs, and any mark counted as music (also in the
  old page inside the shell). The user: podcasts may well keep playing, but it should be a
  choice. Now the web app tells `song` (`_ATV`, `_PRIVATELY_OWNED_TRACK`), `music-video`
  (`_OMV`, `_UGC`, `_OFFICIAL_SOURCE_MUSIC`), `podcast` and `video` apart, and Settings,
  YouTube, chooses which keep playing when YouTube is left: songs, music videos and
  podcasts at first, ordinary videos pause. The list of marks is from a third-party library
  (ytmusicapi_dart's `VideoType`), not from YouTube.
- Opening YouTube played a video by itself, after it had been paused from the top bar:
  opening an app always sent MPRIS `Play`. Now only a pause from leaving is continued on
  opening (a parked game in Eden always is).
- Opening Jellyfin paused YouTube's music at once, and opening YouTube again then
  continued it. The user: only pause when the other app plays something itself. Now an app
  that starts playing pauses the others, and that pause isn't continued on opening. A
  photo's video no longer pauses anything (the user: it shouldn't interrupt background
  music; maybe the music gets quieter, later).
- A paused ordinary video had nothing in the top bar. The user: show it there; OK opens
  YouTube to continue it. It then showed the title for about a second and turned to
  "YouTube": once the web app hides and freezes the page, Chromium's player says
  `Stopped` with empty metadata. So the shell keeps the title of a video that leaving
  paused, and on opening sends Play only once the player is back to `Paused` (at most 5 s
  later), since a Play that reaches a frozen page may be lost.
- That didn't continue the video either: after the page woke, Chromium's player went from
  `Stopped` straight to `Playing` (the user's own press), never `Paused`, so no Play went
  out; the user saw YouTube's interface loading after the wake. In the shell before, the
  page was frozen too, but it seemed loaded already. Now the shell asks the web app
  (`Resume` on `local.webapp.youtube`), which plays the main video in the page once the
  page runs, and a page that was just left stays unfrozen for a minute. Not known yet
  whether the loading after a wake is the freezing itself.
- Coming back within the minute worked. After more than a minute YouTube showed "Who's
  watching?" and the video's place was gone: YouTube treats a page woken from a freeze
  like a TV app brought back, it seems. Before, inside the shell, the page was frozen as
  well, so the difference isn't understood. Now the web app never freezes: a page left
  with nothing playing is only hidden, which Chromium throttles anyway. Not known yet
  whether YouTube also shows the picker after being hidden for long.
- Hidden for a few minutes, then shown: YouTube loaded the video again and continued from
  the last point it had seeked to, not from where it was paused. The user: keep it open
  for a while; the screensaver, screen-off and sleep times are there anyway, and an app
  suspend time fits beside them. Now Settings, Apps, has a web app suspend time, one for
  every web app since more are to come (half an hour at first): only then is the page
  hidden.
- "Boneklezmer - Extended" (an extended track uploaded as an ordinary video) paused when
  YouTube was left: it has no music mark. Its player response has no category either: on
  the TV page it holds only `responseContext`, `playabilityStatus`, `streamingData`,
  `heartbeatParams`, `playbackTracking`, `captions`, `videoDetails`, `playerConfig`,
  `storyboards`, `trackingParams`, `adBreakHeartbeatParams` (no `microformat`), and
  `videoDetails` only ID, length, channel, thumbnail and flags. But YouTube shows a music
  note on its tile and offers "Switch to audio" in the player, for this video and not for
  others. Looked at with DevTools (a temporary drop-in with `QTWEBENGINE_REMOTE_DEBUGGING`,
  removed again): the player's actions (`ytlr-player-actions-container`,
  `__instance.props.data.settingActions`) include
  `TRANSPORT_CONTROLS_BUTTON_TYPE_MUSIC_DISPLAY` (icon `AUDIO`, a popup "Choose what you
  want to appear on the screen while you're playing music", signals `AUDIO_MODE` and
  `VIDEO_MODE`). Recorded every 2 s: there for this video with the controls shown and
  hidden, never for an ordinary video (a Wind Waker video). Now a video without a mark but
  with that action counts as a music video.
- Tried: it paused the first time, kept playing every time after (also after a restart of
  YouTube). The log: a video counts as `video (no mark)` for about two seconds after it
  opens, until the player's actions are there and it turns `music-video (no mark, music
  display)`. The first time it was left two seconds in, still inside that window. The user:
  note it, don't pursue it now.
- Stopping the web app (`systemctl --user restart`) once ended in "double free or
  corruption" and a core dump on the way out. Not looked into yet.
- How long an app stays loaded when left became a setting (Settings, Apps): YouTube stays,
  as it did inside the shell; Jellyfin closes after ten minutes, as before.

## Steam unstable: hangs and lag (2026-11-28)

Reported by the user: Steam locks up and restarts nearly every time it is opened (for
example to start projectM), and afterwards it often lags until "Restart Steam" from its
power menu. Looked at from Steam's logs (`webhelper.txt`, `cef_log.txt`,
`steamui_*.txt`), the journal and gamescope's root properties, up to 19:50.

- **The lock-ups are the menu hang from 2026-11-22** (The shell in use), now far more often.
  Every one begins at `MainMenu … WasHidden 0` and ends 15–16 s later with the watchdog's
  kill (`steam-ui-watchdog`: "has been spinning for 15 s") and Steam rebuilding its
  interface ("Applying safe browser shutdown workaround", a new `SP BPM` window). Menu
  openings that hung: 11-27, 6 of 47; 11-28, 6 of 11 (11:58:37, 12:58:11, 16:13:04,
  16:14:17, 19:35:45, 19:37:33). Openings from the shell and from inside Steam both hang
  (12:58:11 came an hour after the shell last did anything; 19:37:33 a minute after a
  fresh Steam restart). Not tied to the web app: it first ran at 16:08, after the first
  two of the day.
- **The lag is the watchdog's doing.** Three of its ten kills since 11-27 took Steam's GPU
  process down with the page: `GPU process exited unexpectedly: exit_code=8704` 0.75–4 s
  after the kill (11-27 11:42:55, 11-28 11:58:53, 12:58:27). 8704 is a raw wait status:
  the process exited by itself with code 34, not killed; *inferred*, Chromium's exit on a
  lost GL context. 10 to 24 s later Steam logged "Disabling GPU acceleration due to runtime
  detect", and from then on it creates its interface as `mode: System window` instead of
  `mode: OpenGL window`: software rendering at 4K, which is the lag. A Steam restart
  starts with GPU acceleration again, which is why "Restart Steam" cures it. Steam's own
  kills of a hung page ("killing unresponsive browser", nine times on 11-21 and 11-22)
  never turned GPU acceleration off.
- Kernel log: no GPU reset or ring timeout at any of these times.
- Three of the day's six hangs (16:13, 16:14, 19:35) came while Steam was in software
  mode, where opening the menu is heavy anyway; whether those were real hangs or only a
  slow software-rendered menu that the watchdog cut short is not known.
- Each menu opening is followed about 3 s later by cecd logging "TV did not respond to
  wake immediately", hung or not: something sends CEC Wake when Steam's menu opens. Not
  the shell, whose `TvPower` wakes only at its start and on its screen waking (its log
  has no wake at those times). Seen since the 11-27 Steam update; not known whether it
  matters.
- Seen on the way, not part of this: Steam's launch of projectM (1358800) at 19:38:47
  failed with `AppError_18`; launched again from the shell at 19:40, Steam waited on its
  launch-options dialog and put 1358800 into the base layer although nothing ran, so the
  shell counted a game as running and stepped aside, and Home did nothing (five presses).
- The YouTube web app, left and hidden, takes 9–12 % of a core all the time; the GPU is
  9–11 % busy with Steam idle on screen.

### Recorded with the watchdog off (2026-11-28, 20:13)

The watchdog stopped (`systemctl --user stop steam-ui-watchdog`) and a read-only sampler
running (`~/steam-menu-watch.py` on gabecube, log in `~/steam-menu-watch.log`: once a
second the GPU's load and every busy thread of Steam's helpers, the web app, the shell,
gamescope and Xwayland), and later `xprop -root -spy` (`~/xprop-spy.log`). Steam in GPU
mode, the shell on screen, the user pressing the Steam button.

- **The first opening hung** (20:13:39, from the shell). It lasted until Steam's own kill
  at 20:15:22 ("killing unresponsive browser"), 103 s. For all of it: the menu's page
  process at 98–100 % of a core on its main thread, running (not waiting); Steam's browser
  process 80 % on its main thread; the GPU process 67–87 %; Steam's client process 40 %;
  Xwayland 30 %; gamescope 10–13 %; the GPU 28–38 % busy. The shell 0–8 %, the web app
  nothing. The idle baseline just before: Steam 6 %, the GPU 0 %. So the menu is not stuck
  but drawing without end, and the work goes through the browser and Steam's client to
  X.
- **This corrects the earlier finding: Steam's own kill also turns GPU acceleration
  off.** At 20:15:29 the GPU process exited (`exit_code=8704`, as after the watchdog's
  kills) and at 20:15:33 "Disabling GPU acceleration due to runtime detect". So the lag
  follows any end of a hung menu now, not only the watchdog's; on 11-21 and 11-22 Steam's
  kills didn't have that effect. Since when it does is not known (the first time is 11-27
  11:43, before that day's Steam update).
- **The next opening hung as well** (20:15:35, in software mode), with the same picture
  plus the GPU process's software compositor (`VizCompositorThread`) at 100 %. Still
  spinning at 20:21:29, six minutes in, and Steam didn't end it this time; the shell and
  the web app were stopped from 20:18:52 and it went on just the same, so nothing of
  theirs fed it. The page process was ended by hand at 20:21:40 (SIGKILL, as the watchdog
  does). The interface came back, but the software compositor stayed at 100 % of a core
  with nothing happening on screen: in software mode Steam's interface costs a core all
  the time, which is what the lag feels like.

### Without the shell, no hangs (2026-11-28, 20:22)

The shell and the web app stopped (`systemctl --user stop tvshell webapp@youtube`, 20:18:52):
gamescope's base layer `413091, 769`, focusable apps only `769`. Steam restarted by the
user (20:22:50, GPU mode), then its menu opened and closed about 80 times from 20:22:57 to
20:30:35, with the Steam button and inside Steam.

- **No hang.** Every opening closed again within 1–8 s. The menu's page process never
  reached 85 % of a core in any sample (its highest 38 %); in a healthy opening it is at
  about 22 %, Steam's browser process under 10 %, the GPU about 25 % busy, against
  100 / 80 / 70 % and Xwayland at 30 % in a hang.
- With the shell running the same day: 6 hangs in 11 openings, and both openings at 20:13
  and 20:15 hung. Not yet ruled out: that a fresh Steam simply hangs less (but 19:37:33
  hung a minute after a fresh start, with the shell running).
- *Inferred:* something present while the shell runs makes Steam's menu draw without
  end. What the shell leaves in place even while Steam has the screen: its window, tagged
  `STEAM_GAME` 2113929217 and so one of gamescope's focusable apps (and the web app's,
  2113929220, which the shell tags); its passive key grabs on the root window; its
  watching of root properties. It writes the base layer only on handoffs, and nothing was
  written during the 20:15 hang.

### The shell back, the hang back (2026-11-28, 20:35)

The shell started alone at 20:35:06 (the web app still stopped), the same Steam session as
the 80 good openings. The user switched between the shell and Steam's menu about once a
second (Steam button, Home). The 7th opening, 20:35:37, from the shell, hung: the same
picture (page process 99 %, browser 72–109 %, Xwayland 36 %), until Steam's own kill at
20:37:09. GPU acceleration stayed on this time.

- At 20:37:13 the shell's window was untagged by hand (`xprop -id … -remove STEAM_GAME`)
  to see whether that ends a hang. Inconclusive: Steam had killed the page 4 s before.
- Left untagged for the next round: the shell runs (key grabs, root watching, base layer
  writes) but its window is no focusable app (`GAMESCOPE_FOCUSABLE_APPS` = 769) and
  gamescope can't show it.

### The tag is the trigger (2026-11-28, 20:38)

With the shell running and its window untagged, 67 openings of Steam's menu from 20:37:30
to 20:42, inside Steam: **no hang**; the page process's highest sample 55 %, never 85 %.
(One rebuild of Steam's interface at 20:38:33 without any spin before it, not explained.)

- So the hang needs a window tagged with one of our `STEAM_GAME` IDs among gamescope's
  focusable apps. The key grabs, the root watching and the base layer writes alone don't
  cause it.
- The user: Steam's menu looks different when opened over a running game. Over the shell
  (`2113929217` focused) Steam takes it for a game it knows nothing about. *Inferred:* the
  in-game form of the menu, for an app ID Steam has no record of, draws without end; and
  as long as our window is focusable, even a menu opened inside Steam can hit it.
- It fits the history: before the shell (10-20 to 11-16) next to no hangs; from 11-21, its
  first day, the hangs. More tagged windows now (the web app's, since today, stays
  loaded) would fit more hangs, not tested.
- The earlier reconnaissance (gamescope focus control, 11-21): a `STEAM_GAME` tag is the
  only way our window gets shown at all, so the tag can't simply go.

### Tagged only while shown: not enough (2026-11-28, 20:47)

Emulated from outside the shell (`~/tag-while-shown.sh` on gabecube, following the
shell's journal): the tag set on Home and on a claim, removed the moment the shell logs
"Steam opened its menu", Quick Access or a release. The user opened the menu from the
shell.

- The first opening hung (20:48:08; the tag was off 0.9 s later; Steam's own kill at
  20:49:02), and so did the third (20:49:22, still spinning at 20:50:08, ended by hand).
  GPU acceleration went off at 20:49:57.
- So the menu that hangs is decided when the Steam button is pressed, while our tagged
  window has the focus; taking the tag away afterwards doesn't stop it. Removing the tag
  while Steam has the screen would still keep menus opened inside Steam safe, but not
  those opened from the shell.

### A known app ID: hangs too (2026-11-28, 20:54)

After a Steam restart, the shell's window tagged with a real installed game's ID,
Isles of Sea and Sky (`STEAM_GAME=1233070`), and the base layer set to `1233070, 413091,
769` by hand.

- Steam rewrote the base layer within a second to `413091, 769, 1233070`: its own UI in
  front, the "game" last. The menu then opened in its in-game form (3840 wide instead of
  615, the user: it showed the game as running), and the second such opening hung
  (20:54:40).
- Untagging the window at 20:57:03 didn't end the running hang; once started, it went on
  until ended by hand (20:57:15).
- Steam's in-game menu over games Steam launched itself has never hung: 17 openings since
  11-21 (Aperture Desk Job and others on 11-27; projectM at 20:00 and Isles of Sea and Sky
  at 20:40 today), some of them with the shell running and tagged.
- So what makes the menu hang is a focusable window that Steam didn't start, under any
  app ID, known or not. The user's thought: Steam may expect something from a running app
  that our window doesn't do. What differs from Steam's games, as far as known: Steam
  starts them (it has their process, `reaper SteamLaunch AppId=…`, their scope), they run
  on the second Xwayland (`:1`) while our windows are on Steam's own (`:0`), and they carry
  Steam's overlay library.

### Not about `:0` either (2026-11-28, 20:59)

A plain Tk window (`~/testwin.py` on gabecube) started by hand on the second Xwayland
(`DISPLAY=:1`, where Steam's games run), tagged `STEAM_GAME=424242` on its top-level
window, and put first in the base layer; the shell's window untagged meanwhile. Steam left
the base layer alone this time (an ID it doesn't know).

- The first press of the Steam button over it, 20:59:45, opened the menu (in its normal,
  narrow form) and hung at once, with the same picture as every hang. The menu never
  showed: it is drawn in Steam's own window, behind the test window, as it is behind the
  shell. Every later press reached only the hung page ("Guide button sent to JS"). Ended
  by hand at 21:01.
- So sharing Steam's Xwayland is not the cause. Left of the differences to Steam's own
  games: Steam started them (their process, their scope) and they carry its overlay
  library; and over a game Steam's menu is shown on top of it, while over a window it
  didn't start, Steam opens the menu in its own window, which gamescope keeps behind ours.

### Inside a hang, with CEF debugging (2026-11-28, 21:18)

The user turned on Steam's CEF remote debugging (Settings, Developer) and restarted the
machine; Steam then listens on `127.0.0.1:8080` only. Tools on gabecube, standard library
only: `~/cdp.py` (DevTools client: targets, profile, pause), `~/cdptrace.py` (a trace from
the browser's endpoint), `~/hang-capture.py` (profiles as soon as a hang has lasted 5 s).
The watchdog, started again by the reboot, ended the first hang (21:18:16) before
anything was looked at.

- `Debugger.enable` on the healthy SharedJSContext made the page process send every
  script and stop answering; Steam ended it as unresponsive (21:19:45). Not to be used.
  `Profiler.start` on a healthy page is light (96 % idle over 2 s).
- In the hang of 21:24 none of Steam's pages answered at all, not even `Profiler.enable`
  within 10 s, and a trace from the browser's endpoint never completed (`Tracing.end`
  waits for the stuck page to hand over its part), after which the endpoint itself stopped
  answering. So the page's main thread is in one task that never ends; JavaScript can't be
  seen from inside.
- Ending the page process by hand (21:29:12) did **not** end the hang: Steam's browser
  process stayed at 72–78 % on its main thread, Steam's client at 37–50 %, Xwayland at
  38–49 %, gamescope 10–18 %, and the shell at 7–14 %, with no page process at all.
- Meanwhile X's input focus flipped between Steam's window (`0x200005d`, which had
  `STEAM_INPUT_FOCUS=1`, `STEAM_OVERLAY=0`) and the shell's (13 of 15 samples on Steam's):
  Steam wanting keyboard input for its menu, gamescope giving it to its focused app, the
  shell. With the shell's tag removed (21:30:25) focus stayed on Steam's window and the
  shell went quiet, but the browser, client and Xwayland went on as before. So the focus
  tug is a side effect; the loop itself runs between Steam's browser process, its client
  and X, and once started it needs neither the page nor the shell.
- Steam was restarted with `systemctl --user restart steam-launcher.service` (21:33:06),
  back in 7 s.

### A window Steam started itself: no hangs (2026-11-28, 21:33)

The same Tk test window, untagged (`~/testwin.py none`), added to Steam as a non-Steam
shortcut (`steam://addnonsteamgame/`, as on 11-21: `~/testwin-shortcut.sh`, app ID
4002630849, now in `userdata/10742561/config/shortcuts.vdf`) and started with
`steam://rungameid/17191168594449268736`. Steam put it into the base layer itself
(`413091, 4002630849, 769`) and gamescope showed it. The shell's window untagged meanwhile.

- **99 openings of the menu over it from 21:34:02 to 21:36:06, no hang**; all in the
  in-game form (3840 wide), shown over the window as over a game; the page process's
  highest sample 53 %.
- Against: the same window started by hand on the same Xwayland and tagged 424242 hung at
  the first opening (20:59), and our windows under 2113929217 or 1233070 hung within a few
  openings.
- So the menu works over a program Steam started, and hangs over a window it didn't, under
  any app ID and on either Xwayland. *Inferred:* Steam's menu is built for "a game Steam
  runs" or "Steam itself"; a focused app Steam has no game for sends it into a loop
  between its browser, its client and X, which then runs on by itself.

### A placeholder game for the shell's window: no hangs (2026-11-28, 21:40)

The test shortcut's program replaced by a placeholder (`exec sleep infinity`), started
through Steam (21:40:46: "Game process added: AppID 4002630849"; Steam then waits for the
game's window). The base layer was `413091, 769, 4002630849` until the shell's window was
tagged with the shortcut's ID (`STEAM_GAME=4002630849`); Steam then put it in front by
itself (`413091, 4002630849, 769`). The shell, seeing an ID that isn't its own, counted it
as a game and stayed passive.

- **31 openings of the menu over the shell, 21:41 to 21:48, no hang**; in-game form, shown
  over the shell; the page process's highest sample 31 %.
- So Steam is content with a process it runs for the app ID; the window doesn't have to be
  that process's. The shell can keep starting and showing its programs as now.
- With Isles of Sea and Sky started on top (21:43:37), Steam's menu switched between the
  two running "games" (the user: the shell can now be reached from Steam's menu while a
  game runs). Steam Input follows: each switch logs "OnFocusWindowChanged to game window
  type: AppID 4002630849, testwin-shortcutsh" or "AppID 1233070" and loads that app's
  controller config. The user: while the game ran, the controller worked in the game but
  not in the shell, and still not after the game had ended. That was the test, not Steam:
  the shell got the stick input (its log, 21:59:43), but it acts on the controller only
  while gamescope's focused app is its own ID, 2113929217, and its window carried
  4002630849.
- Ending the placeholder (22:00:31, "Game process removed: AppID 4002630849") left the ID
  in the base layer and on screen as long as a window carried it; once the shell's window
  had its own ID back, Steam dropped 4002630849 and the shell claimed the screen again
  (22:01:45).

### Decided: a Steam shortcut per program (2026-11-28, night)

With the user, after the placeholder test:

- Every program the shell shows gets a non-Steam shortcut: TV (the shell), YouTube,
  Jellyfin, Ring Fit. Their command is one launcher, `tv-launch <unit>`, which starts the
  program's user service and waits while it runs; it stops the service when Steam ends it
  (Exit game). "Real" in that starting one in Steam's library starts the program, and
  idempotent: a running program is only shown, never started twice.
- Rejected: Steam running the programs themselves as its children. Steam's overlay library
  would sit inside Qt WebEngine and Jellyfin's player (the user: not where it doesn't
  belong), the programs would stop being our user services, and what a Steam restart does
  to running games is unknown.
- Fixed app IDs `0xFE0000xx` (the high bit Steam wants for shortcuts; the low byte the
  shell's numbering). Steam no longer derives a shortcut's ID from its path and name: the
  test shortcut got 4002630849, and none of `crc32(exe + name) | 0x80000000` and its
  variants gives that. So the IDs are written into Steam's file by us, as Steam ROM Manager
  does; whether Steam keeps them is to be seen.
- Steam's file is binary VDF and Steam writes its own list back over it, so it is changed
  only while Steam is down. A stop of `steam-launcher.service` is not enough time: the
  session starts Steam again at once (`Upholds=`), and a write right after the stop met a
  running Steam (22:16:36). So a drop-in for Steam's unit runs the writer as
  `ExecStartPre=` before every Steam start.
- The shell asks Steam for the TV shortcut whenever Steam runs without its launcher, no game
  runs and the shell isn't stepping aside; managed apps are started through Steam.
- Grouping them in a "TV" collection in Steam's library: tried through the shortcuts'
  `tags` field, which may or may not still become a collection.

### The shortcuts on the TV (2026-11-28, 22:21)

- Installed 22:21:50: the drop-in wrote the four entries before Steam started ("4 shortcuts
  written" in `steam-launcher`'s journal), and Steam kept the IDs: `0xFE000001` and the
  others are what it runs (`reaper SteamLaunch AppId=4261412865 -- …/tv-launch
  tvshell.service`), and the file was unchanged after Steam was up.
- The deployed shell (22:22:04) asked Steam for TV within a second; Steam put
  `4261412865` into the base layer and the shell claimed the screen. YouTube's shortcut
  started its service from inside Steam's launch environment (`systemctl --user` works
  there).
- The TV launcher went on running through the shell's restart (22:24:22), as meant.
- No collection appeared, also after a Steam restart: the `tags` field no longer makes one.
- The user, after trying it:
  - Steam no longer locks up.
  - The Steam button over the shell: the menu opened, then Home did nothing, a second press
    of the Steam button gave a black screen, and Home from there too.
  - Opening YouTube that wasn't running plays Steam's game-start sound.
  - Switching between the shell and YouTube, from the shell or from Steam's menu, ends in
    black screens, or the right thing shows while Steam keeps the input. Exit game works;
    a Steam game started from the shell and left works as before.
- The shell's journal shows why:
  - The shell still stepped aside when Steam's menu opened (it gave the base layer back,
    `413091, 769`), but Steam now counts the shell as its running game and put it back in
    front 60 ms later (`413091, 4261412865, 769`). The shell took that for TV chosen in
    Steam and claimed the screen, covering Steam's menu, which kept the input.
  - Steam keeps its own current game, the one last started or chosen in it, and puts it
    back in front on its next focus change: after Home had put the shell first, Steam wrote
    `413091, 4261412868, 769` again (YouTube). The shell rewrote, Steam rewrote; 40 base
    layer writes in half an hour of trying.
  - The "Steam restart" guard fired on these writes too ("ignoring Steam's blur write
    while Steam is starting"): it takes any Steam write without our ID first for a
    restart.

### Switching through Steam doesn't work; switching windows does (2026-11-28, 22:58)

- `steam://rungameid/` for a shortcut that already runs doesn't bring it to the front:
  Steam starts it once more, waits for the running one ("LaunchApp changed task to
  WaitingPrevProcess") and gives up 5 s later ("LaunchApp failed with AppError_16"). So
  the shell can't switch between our programs by asking Steam.
- While YouTube's window was focused, `GAMESCOPE_FOCUSED_APP` was written about 60 times a
  second (same value), not while the shell's was. Each write wakes everything that
  watches the root window, the shell included. Not looked into.
- gamescope has a second control property, `GAMESCOPECTRL_BASELAYER_WINDOW` (a window ID;
  it was 0). Set to the shell's window, gamescope showed the shell although YouTube's ID
  was first in the app list. With YouTube's window tagged with TV's ID (`0xFE000001`) and
  the property set to that window, gamescope showed YouTube, focused app TV, focused
  window YouTube's; set back to the shell's window, the shell. So several windows can
  share one app ID, and the property picks which one is shown.
- Steam's `steamui.so` names `GAMESCOPE_FOCUSABLE_WINDOWS` and `GAMESCOPE_FOCUSED_WINDOW`
  but no `GAMESCOPECTRL_*` property apart from the screenshot request. *Inferred:* Steam
  writes the window property, if at all, only from its window switcher (Quick Access,
  for games with several windows).

### Decided: one game, TV (2026-11-28, 23:00)

With the user ("at worst, we learn more"):

- Every window of ours carries TV's ID; the shell chooses which one gamescope shows with
  `GAMESCOPECTRL_BASELAYER_WINDOW` and clears it when a game or Steam's own screen should be
  in front. Steam sees one game of ours, so it has no other of ours to put back in front.
- The shell no longer steps aside for Steam's menu or Quick Access (over a game Steam runs,
  Steam draws them on top), and no longer reads Steam's log or sends Ctrl+2. It follows
  Steam's writes instead: Steam's screen in front of TV, step aside; TV in front again, take
  the screen.
- The apps start as plain services again (no Steam start sound); their shortcuts go.
  YouTube's on-screen check compares gamescope's focused window with its own, since the
  focused app is TV for every window of ours.
- The launcher no longer stops the shell when Steam ends it: a Steam restart would
  otherwise close the TV for good (nothing starts the shell again). The shell asks Steam for
  TV again instead.
- Given up for now: YouTube's way back to Steam when it was opened over Steam (the shell
  steps aside, and Steam may put TV back in front at once).

### Deployed (2026-11-28, 23:10)

- The old launchers were ended with SIGKILL first, so their stop step didn't close YouTube
  or the shell. Web app and shell deployed 23:09:58: the new shell saw
  `413091, 769, 4261412865` (Steam's own screen first, left by the old shell's exit),
  stepped aside, and took the screen when Steam put TV back in front 80 ms later, naming
  its window (`0x3000011`).
- The reinstall restarted Steam (23:10:1x): the shell and YouTube kept running, the TV
  launcher was gone, and the shell asked for TV again (23:10:23). Steam held that start at
  "LaunchApp waiting for user response to ShowInterstitials", a screen of its own, and put
  its screen in front, so the shell stepped aside. The user saw several error messages and
  restarted the machine, to judge the new design from a clean start.
- That screen is Steam Input's launch notice (`ControllerConfigInterstitialStore` in
  `webhelper_js.txt`; on 11-21 it showed controller pictures and "external controller").
  Home had covered it again, so TV's start waited from 23:10:23 until the reboot, the
  shell asking again every 35 s (`ExecuteSteamURL` each time, nothing else). It showed up
  when the user turned the controllers off. Meanwhile TV wasn't a running game.
- Steam's English strings name the notice's pages ("Non-Verified Games", "Grab a
  controller and kick back!", …) and offer "Don't show this on future games"; Settings,
  Developer has "Game Launch Interstitials Seen" with a Clear All button. So it can be
  turned off once.
- After the reboot (23:17): the shell claimed the screen, asked for TV (23:17:15), Steam
  held the start at the notice and put its screen in front (`413091, 769, 4261412865`),
  and the shell stepped aside. But the TV showed Steam's home screen with TV first in it
  ("No playtime yet") and no notice. Connecting the Steam Controller brought Steam's screen
  up for a moment. Starting TV from Steam's home (23:18:58) showed "launching" for about
  5 s, then Steam put TV in front (`413091, 4261412865, 769`) and showed the shell's
  window, which carries TV's ID, without any TV process: the start of 23:17:15 still
  waited at the notice, and every later request (every 35 s) only logged
  `ExecuteSteamURL`.
- The notices, from Steam's code (`steamui/sp.js`): Intro, NonVerifiedGame, Gyro,
  RemotePlayConfirm, AppLauncherInteractionIssues, AppHasSmallText,
  ExternalControllersAndSIAPI, IntroToActionSets, IntroToSteamInputGames, IntroToVRTheater,
  GamepadRequired ("Grab your controller!"), GamepadRecommended ("Grab a controller and kick
  back!"), CurrentGamepadUnsupported, CurrentGamepadSteamInputOptIn, VRRequired,
  HDRRequiresUserAction, UnclaimedEntitlement. Each shows every time, once, or once per
  game; which are seen is kept in `localconfig.vdf` (`Deck_ConfiguratorInterstitials…`).
  *Inferred:* TV's is one of the gamepad ones, which waits for a controller: after a boot
  the Steam Controller is asleep and the remote isn't a gamepad to Steam. Not confirmed.
- The user answered such a notice for each start of our shortcuts earlier in the evening
  (`OnGameActionUserRequest … ShowInterstitials` at 22:40, 22:43, 22:47, 22:58, 23:09).
- After "Restart Steam" (23:21:31), with the Steam Controller on, TV's start at 23:21:55
  waited for the notice and went on in the same second ("continues with user response
  ShowInterstitials", then `ShowNoControllerConfig`, "Game process added"), with nothing
  on screen. TV ran and the shell was on screen. *Inferred:* the notice waits for a
  controller and passes by itself when one is there. To check at the next boot with the
  controllers off.

### Tried by the user, and given up (2026-11-28, 23:22 to 23:43)

- No hang: about 30 openings of Steam's menu from 23:21 to 23:28, the watchdog quiet.
- Steam button, then B: works. Steam button, then Home: Home does nothing. Steam draws its
  menu over TV as over a game; the shell gets Home but is in front already, and only Steam
  can close its menu.
- YouTube from the shell works, Steam's menu over it too; Home from there doesn't.
- Steam's library from its menu: Steam put its screen in front (`413091, 769, 4261412865`,
  23:26:15), the shell stepped aside; Home took the screen back (23:26:17). After that
  Steam couldn't be reached again: its menu opened over TV (many `MainMenu … WasHidden 0`
  in the in-game form), but choosing its library wrote nothing to the base layer, since
  Steam still took its library to be showing.
- A Steam game started from the shell and left: works.
- The user: Steam's interface coming up after a boot or a wake (as at 23:17) is a
  dealbreaker; Steam locking up is acceptable in comparison. Long term the plan is to
  leave stock SteamOS for a base of our own.
- Decided: back to the shell as committed (`0542173`: its own IDs, stepping aside for
  Steam's menu, the watchdog for the hangs). Web app and shell redeployed 23:43:2x; the
  TV launcher ended; the shortcut and the drop-in taken out of Steam with a Steam restart
  (23:43:41: "0 shortcuts written"; `shortcuts.vdf` stays, empty). The shortcut tool,
  launcher and shell changes are not in the repository.
- CEF remote debugging turned off again (its flag file,
  `~/.local/share/Steam/.cef-enable-remote-debugging`, removed; takes effect at Steam's next
  start). The tools of the day and their recordings are kept on gabecube in
  `~/steam-hang-tools/` (`steam-menu-watch.py`, `cdp.py`, `cdptrace.py`,
  `hang-capture.py`, `xprop-spy.py`).
- During that second hang no root window property changed at all (`xprop -root -spy`),
  nor any property of Steam's Big Picture window. So it is not a tug-of-war over
  `GAMESCOPECTRL_BASELAYER_APPID` or the blur property with the shell.
- `perf record` works on our own processes without root (`perf_event_paranoid` 2), but
  `libcef.so` and `steamui.so` have no symbols: the page process is in V8's JIT code and
  libcef, Steam's client in `steamui.so`, `libX11` and the clock. Nothing named.

## A music visualizer (2026-11-28)

The start of a visualizer of our own: what two references teach, whether projectM works on
the machine as it is, and a proposal. Nothing built or decided yet.

### vizz.fm

- A free visualizer in the browser, by one developer (Mat Preziotte), continued from his
  party-mode (d3.js, 2014). Sound comes from the microphone, a file, a SoundCloud link, a
  stream, or a captured tab or the system's sound (Chromium-based browsers only).
- It renders with three.js on WebGL (its changelog and pages). Its scripts weren't read, so
  the shaders' language and its other libraries are not known.
- It isn't Milkdrop and doesn't load `.milk` files. It has 12 "scenes", each with its own
  code and controls (colours, speed, intensity, geometry, camera, effects such as bloom,
  kaleidoscope and CRT), and about 70 presets, each a saved set of one scene's controls. A
  preset travels as a link (`/app/?preset=<base64 of "config-…">`). The preset format is not
  published.
- Its sound processing has settings: gain, a noise gate, bass attenuation, and a linear, log
  or mel frequency scale. Bass, mids and treble each drive parameters. It fades between
  presets in 0.3–2 s. FFT size and beat detection aren't documented.
- Not open source: code, shaders and presets are "All rights reserved", and copying or
  reverse engineering needs written permission. Only its ideas can be used.
- What to take from it: the split between a scene (code: a shader program that declares its
  parameters) and a preset (a description and values for one scene's parameters). A few
  well-made scenes give many presets, and a preset is small and easy to make, describe and
  share. Also a few sound settings for everything, rather than each preset doing its own.

### projectM

libprojectM reimplements Milkdrop 2 as a library (GitHub `projectM-visualizer/projectm`,
read on master and in the release notes).

- **Versions.** The latest release is 4.1.8. Master is 4.2.0 and adds
  `projectm_opengl_render_frame_fbo` (render into the caller's framebuffer),
  `projectm_create_with_opengl_load_proc` (the caller resolves GL functions) and
  `projectm_set_frame_time`.
- **API (C).** `projectm_create()` uses the caller's current GL context (NULL without one).
  Then `projectm_set_window_size`, `projectm_load_preset_file` or `_data` with or without a
  soft transition, and `projectm_opengl_render_frame[_fbo]` once a frame. Parameters: preset
  duration (30 s), soft cut (3 s), hard cuts on beats (off), beat sensitivity, mesh size
  (32×24, 8–300), FPS, aspect correction, texture paths. Callbacks for when it wants the next
  preset and when one fails to load. A playlist (folders, shuffle, history) is a separate
  small library, `libprojectM-4-playlist`.
- **GL.** OpenGL 3.3 core or OpenGL ES 3.2 (a build option), C++14. GL functions come from a
  bundled glad with its own resolver for GLX and EGL. It renders into the caller's context
  and knows nothing about windows. When the target has more than 8 bits per channel, its
  internal buffers are 10-bit.
- **Sound.** It captures nothing: the program hands in PCM with `projectm_pcm_add_float` (or
  int16 or uint8), interleaved, mono or stereo, −1…1, any amount per call. It keeps the last
  576 samples per channel for the waveform and makes a 512-bin spectrum with Milkdrop's own
  FFT. From that come `bass`, `mid`, `treb` and their smoothed `_att` values, where about 1
  is "normal". A mutex guards the input buffer, so an audio thread can feed it while the
  render thread draws. It asks for no sample rate.
- **Preset format (`.milk`).** An INI-like text file. A header (`MILKDROP_PRESET_VERSION=201`,
  `PSVERSION_WARP=2`, …), then `[preset00]` with about 100 base values (decay, gamma, zoom,
  rotation, warp, the waveform's mode and colour, borders, motion vectors, echo), then
  numbered lines of code:
  - `per_frame_init_N` and `per_frame_N`: equations run once a frame, in Milkdrop's
    expression language (ns-eel2; projectM has its own, `projectm-eval`). They read `time`,
    `frame`, `fps`, `bass`, `mid`, `treb` and the `_att` values and write the base values.
    `q1`…`q32` carry values on to the other stages.
  - `per_pixel_N`: equations per vertex of the warp mesh (`x`, `y`, `rad`, `ang`). They run on
    the CPU, which is why mesh size costs time.
  - `wavecode_K_*`/`wave_K_*` and `shapecode_K_*`/`shape_K_*`: up to four custom waveforms
    and four custom shapes, each with its own values and equations (per point for waves).
  - `warp_N` and `comp_N`: two pixel shaders in Milkdrop 2's HLSL dialect (`shader_body`,
    `tex2D`, `GetBlur1`, `sampler_main`, `texsize`). The warp shader makes the next frame out
    of the last one (feedback); the composite shader makes what is shown. projectM translates
    them to GLSL with a bundled HLSL parser (hlslparser) when it loads a preset. Most presets
    that render wrong or black fail there (release notes; an open issue lists 67 Cream of the
    Crop presets that don't compile).
  - Example: "suksma - trapped in fecality.milk", 343 lines: 8 init lines, 18 per-frame lines,
    a warp shader that blends the last frame with a warped copy of itself and darkens it,
    and a composite shader that adds relief from the blur.
- **Presets.** The projectM project's packs: Cream of the Crop (9,795 presets in 10 folders by
  kind: Dancer, Drawing, Fractal, Geometric, Hypnotic, Particles, Reaction, Sparkle,
  Supernova, Waveform), the classic projectM pack (about 4,000), En D (about 50), Milkdrop's
  originals, and a "MegaPack" of more than 130,000. 8,251 of Cream of the Crop's presets have
  warp or composite shaders. Licence: almost none were released under any licence. The
  pack's LICENSE says it is "safe to assume" they are public domain, and authors can ask for
  removal. That is the maintainers' view, not a grant.
- **Licences.** libprojectM LGPL-2.1, projectm-eval MIT, hlslparser MIT, the SDL frontend
  GPL-3, the Qt frontend and the Rust bindings LGPL-2.1. Linking libprojectM as a shared
  library leaves our program's licence up to us.
- **Frontends.** projectMSDL (`frontend-sdl-cpp`: SDL2, POCO, Dear ImGui) is the main one and
  is what Steam ships. There is also frontend-qt (Qt 5/6, capture from PipeWire, PulseAudio
  or JACK) and a Rust one (SDL3, in progress). projectMSDL captures through SDL with monitor
  sources included (`SDL_AUDIO_INCLUDE_MONITORS`). It is driven by keys: N and P for next and
  previous, R random, Space lock, Backspace back in history, Up and Down for beat
  sensitivity, Escape for its settings window (ImGui, made for a mouse), Ctrl+F full screen,
  Ctrl+I the next audio device, the mouse wheel for next and previous.

### projectM from Steam on gabecube

- Steam app 1358800, "projectM Music Visualizer", installed by the user at 19:38–19:39 in
  `~/.local/share/Steam/steamapps/common/projectM/` (142 MB): `projectMSDL`,
  `projectMSDL.properties`, Cream of the Crop in `presets/`, the texture pack in
  `textures/`. Steam runs it with the tool "native", without the Steam Linux Runtime.
- `projectMSDL` 2.0.0 has libprojectM 4.1.0 linked in and was built on GitHub's runners
  against SDL 2.0.20. It runs on SteamOS's own SDL2 (`sdl2-compat` 2.32.70 over SDL3 3.4.12),
  freetype and libglvnd, and needs nothing else.
- **Started from the shell's tile, it never ran.** At 19:40:00 the shell launched it
  (`steam://rungameid/1358800`). Steam logged `LaunchApp waiting for user response to
  ShowLaunchOption` and was still waiting ten minutes later. Its appinfo lists four launch
  entries: Windows, macOS, Linux and a Windows `game.exe` of type "none". *Inferred:* Steam
  asks which one to run, in a dialog nobody saw. gamescope's list then held `413091, 769,
  1358800` with the focus on Steam (769) and the shell's ID not in the list. *Inferred:* the
  shell takes 1358800 for a running game and doesn't take the screen back. Home, pressed five
  times, did nothing. Left as it was; noted for the session looking at Steam's instability.
- **Run by hand** for 12 s (`DISPLAY=:0` from `gamescope-environment`, untagged, so not on
  screen): with `--fullscreen=1` it made a 3840×2160 window with `WM_CLASS` `projectMSDL`,
  played a random Cream of the Crop preset and used about 105 MB of memory. One CPU reading
  (30 % of a core in the first seconds) is not a measurement. Frame rate and GPU load at 4K
  weren't measured.
- **Sound.** With SDL's default audio driver (SDL3's PipeWire driver) the only capture device
  is "Default capturing device", and opening it fails: "No default audio device available".
  With `SDL_AUDIO_DRIVER=pulseaudio` it opens as a record stream on source 1797,
  `alsa_output.pci-0000_03_00.1.hdmi-stereo.monitor`. That is the HDMI sink's monitor and
  the machine's only source, delivered as float, 2 channels, 44.1 kHz resampled from 48 kHz.
  So it sees everything the machine plays, the keep-alive tone too (20 Hz at −50 dB;
  *inferred:* too quiet to move anything).
- The test wrote `~/.config/projectM/` (a log and an empty settings file), since removed.
- **As a managed app** it could work: a unit that runs it with `--fullscreen=1` and
  `SDL_AUDIO_DRIVER=pulseaudio`, and `windowClass: "projectMSDL"`. What it lacks: the
  remote's keys don't fit (Left, Right and OK do nothing; Escape opens a settings window made
  for a mouse), there is no Back to leave, and it lives in Steam's folder and changes with
  Steam's updates. A `.properties` file and a key map of our own would make it usable for a
  trial. For good use it would need our own patched build of the frontend (GPL-3) anyway.

### libprojectM in the toolchain image

Built master (4.2.0, commit 9e26f5b, projectm-eval as a submodule) in
`tv/toolchains/steamos-3.9:dev` with the network off. It configures and builds without
changes (CMake, Ninja, and the image's flex and bison for projectm-eval) in under a minute.
The source must be writable, because projectm-eval generates its scanner and parser into its
source folder. Result: `libprojectM-4.so.4.2.0` (2.0 MB) and
`libprojectM-4-playlist.so.4.2.0` (90 kB), which need only libstdc++, libm, libgcc_s and
libc; GL is looked up at run time. Not yet run on the machine.

### Proposal (to discuss)

A program of our own, `apps/visualizer`, built like the others: Qt Quick with C++, a user
service that the shell starts and shows.

1. **Rendering: libprojectM as a library, not only its format.** Reimplementing Milkdrop
   (the expression language, the HLSL dialect, the warp mesh, the blur passes, transitions)
   would take years, and projectM has done it. With it, the ~10,000 existing presets work
   from the first day. Use a pinned commit of 4.2 (for rendering into our framebuffer),
   built in the toolchain image and shipped as a `.so` next to the program, which keeps the
   LGPL simple. It draws into a framebuffer in a Qt Quick item (`QQuickFramebufferObject`,
   with the window on Qt's OpenGL backend), so the program's own Qt Quick can draw on top: a
   preset's name and description when it changes, and what is playing.
2. **Presets: our own descriptions around the existing ones, and later our own kind beside
   them.** 10,000 presets can't be browsed with a d-pad, and many are poor or broken. So the
   program shows lists that we make. A list names presets, and each preset gets a
   description of ours: name, author, a sentence, tags, rating, how long it shows, whether it
   works. The `.milk` files stay as they are. The deploy downloads them from a pinned commit
   of the preset pack; they aren't kept in this repository because their licence is
   unclear. Later, presets of our own kind, split as vizz.fm does: a "scene" is a folder with
   GLSL shaders (several passes with feedback, like Milkdrop's warp and composite) and the
   parameters it declares; a preset is a description and values for one scene. Look at an
   existing format for the scene before we make one up: ISF, the Interactive Shader Format,
   puts JSON in a comment at the top of a GLSL file and has inputs for audio and FFT.
3. **Sound: a PulseAudio record stream on the default sink's monitor** (`@DEFAULT_MONITOR@`),
   through libpulse as the shell already does for volume. PipeWire serves it, as the test
   above showed. 48 kHz float stereo goes into `projectm_pcm_add_float` from the stream's
   thread. Still to measure: how long the sound takes from the machine's output to the ear
   (HDMI, the TV, the soundbar). Otherwise the picture comes before the sound; the program
   can hold the sound back by that much.
4. **In the shell**, in this order:
   - A tile that opens it as a managed app, with its own app ID and `windowClass`; Back
     leaves. Keys: Left and Right for the previous and next preset, OK to keep this one
     (lock), Up and Down to change the list, a key for the description. It plays nothing
     itself, so it has no MPRIS player. While there is sound it counts as activity for idle,
     as the shell's own videos do.
   - Behind music playing in the background: when something plays that keeps playing when
     left (`background`) or shows only a cover (`coverOnly`), the screensaver may show the
     visualizer instead of photos (a setting). That suits the OLED: nothing stays still.
   - Later, perhaps as the picture of a music player of our own.

Open for the user:

- libprojectM as the renderer, or a program that is ours top to bottom (then only our own
  scenes, without the Milkdrop presets)?
- First try projectMSDL from Steam as a managed app (a unit and a key map), or go straight to
  our own program?
- Which places: the tile, the screensaver behind music, or both?
- Which look matters more: vizz.fm's (a few polished scenes) or Milkdrop's (many wild
  community presets)?

### projectM from Steam, tried by the user; decided (2026-11-28, evening)

Steam came free of its launch question by itself after a while, and the user could open
projectM. As a TV program it doesn't work:

- Its menus are made for a mouse, not a TV or a controller.
- Many presets are too fast and too wild, or don't fit the music; some are broken. A random
  one at start is often a flashing mess.
- Presets change on a fixed timer.
- As a Steam game there is no way back to the shell, and when the music stops it stays on
  screen until someone deals with it.

Decided:

- **libprojectM as the library** for the drawing, in a program of our own that fits the
  shell.
- **A selection of good presets**, not the whole pack at random.
- **Presets change when it suits the music**, for example when the song changes, not on a
  fixed timer.
- Not decided yet: where it starts from. Candidates are the screensaver while music plays,
  a tile, and the power menu.

### The scaffold (2026-11-28, night)

`apps/visualizer`, built in the toolchain image, not yet run on the machine
([apps/visualizer/DEVELOPMENT.md](../apps/visualizer/DEVELOPMENT.md)): one list of three
presets, Left and Right through it, Back leaves, a Visualizer tile on Home.

- `parec -d @DEFAULT_MONITOR@` on gabecube records the HDMI sink's monitor through
  PipeWire, but only with a small fragment (`--latency-msec=20`): with its default it wrote
  nothing in two seconds. PulseAudio's default record fragment is about two seconds. The
  program asks for 10 ms.
- The three presets in the first list are picked by their authors' names only (Geiss,
  Rovastar, Flexi), not looked at: `reviewed: false`.
- The texture pack (`presets-milkdrop-texture-pack`) names no licence either. Like the
  presets, the deploy downloads it from a pinned commit; this repository has only our lists.
- Each preset's description is in the list for now. Whether it belongs in one catalogue
  instead (a preset in two lists, described once) is left until there is a second list.
- The web app's `OnScreen` and `ShellClient` moved to `shared/app` (`TvShared.App`): the
  visualizer needs both, and neither knew anything of websites.
- In the shell: on screen while any app plays, the visualizer counts as watched for idle;
  left, it closes after a minute.

### First run on the machine (2026-11-29)

Deployed with the shell and the web app.

- projectM 4.2.0 starts in Qt Quick's OpenGL context (`projectm_create_with_opengl_load_proc`
  with Qt's `getProcAddress`) and draws into the item's framebuffer at 3840×2160. Tides took
  about 5 % of one core; the GPU's share was not measured.
- It records from `alsa_output.pci-0000_03_00.1.hdmi-stereo.monitor`, the default sink's
  monitor.
- **The tile didn't open the second time.** The shell's one-minute timer stopped the
  visualizer, and the process never ended: it sat in systemd's `stop-sigterm` with every
  thread idle, and each press of the tile only queued another start behind the stop.
  `/proc/<pid>/status` showed SIGTERM caught (`SigCgt` bit 0x4000) though the program sets no
  handler: SDL, which `GamepadInput` uses, catches SIGTERM and SIGINT and turns them into an
  SDL quit event, which nothing of ours reads. The shell and the web app didn't hit this
  because each already turned SIGTERM into a Qt quit, for their own reasons (the shell hands
  the screen back to Steam, the web app writes its profile). That code moved to `shared/app`
  (`quitOnTermination`), and the visualizer uses it: it now stops in well under a second. It
  would have hung for systemd's 90 s and then been killed.
- It closed once while the user watched: that was a test of ours stopping the service at
  the moment the user opened the tile, not a fault.
- The user found it looked good, and wanted more and better presets.

### Every preset, marked by the viewer (2026-11-29)

Decided with the user: no hand-made lists for now. The visualizer offers every preset of
Cream of the Crop; the viewer marks the good ones with the remote (Up) and turns off the ones
they don't like (Down); the good ones change by themselves when the song changes, with a
change after five minutes on the same song. Presets projectM can't load are marked broken by
the program. The marks stay on the machine, not in the repository: they are the viewer's
taste. How it works: [apps/visualizer/DEVELOPMENT.md](../apps/visualizer/DEVELOPMENT.md).

- Rejected for now: picking presets by their authors' names (the first list did that,
  unseen), and an automatic pass that renders every preset and leaves out the flashing and
  fast ones before anyone looks. That pass stays possible later, to make going through
  everything quicker.
- Cream of the Crop's four "! Transition" presets fade to black and are left out: 9,791
  presets remain.
- What a new song is: YouTube's player (Chromium's MPRIS) gives `xesam:title` and
  `xesam:artist` with each video, and a `mpris:trackid` of its own; the visualizer takes a
  change of title or artist, as the shell does for its top bar.

### Checking every preset (2026-11-29)

- The user went through about 130 presets: 41 good, 92 off, none broken. Loading errors
  alone would have kept none of the 92 away.
- projectM fails a preset only when the file can't be read. A warp or composite shader that
  doesn't translate from HLSL or compile, per-frame or per-pixel equations that don't
  compile, an image not found: each is logged, and the preset runs with a plain default in
  its place ("Like Milkdrop, only this code block is disabled", in its source). So the
  visualizer never saw those, and some of the 92 may have been such. Everything, compiling
  the shaders included, happens inside `projectm_load_preset_file`, so what projectM logs on
  that thread during the call belongs to that preset (`projectm_set_log_callback`, per
  thread, since 4.2).
- Decided with the user: the visualizer marks such a preset broken while it is watched, and
  a check goes through all of them by itself first. It measures and doesn't judge, so its
  limits can be tuned on the results.
- Trial on the machine, offscreen at 512×288 on gamescope's X display, run by hand from a
  folder in `/tmp`: 20 presets in 5 s. Three presets broken on purpose: equations (`zoom = =
  sin(`), a warp shader with no braces, a file of garbage. Each was caught, the first two as
  problems with projectM's message, the last as failed.
- The same preset measures a little differently from run to run: presets use random numbers.
- The whole pack, as a transient user service (`systemd-run --user`, Nice 10): 9,791 presets
  in 45 minutes, 0.3 s each, loads of 1 to 24 ms. None failed. 533 logged problems:
  - 300 only images not found, 16 names the texture pack lacks ("pic" 86 presets, "rose"
    76, "shub1" 52, "grad3" 47, …). Three of the user's good presets are among them, so a
    missing image doesn't count as a flaw, in the check or while watching.
  - 233 a shader or equations replaced: composite shaders 136, other fragment shaders 63,
    per-frame code 49, warp shaders 36, per-pixel code 10, custom shapes 8 (a preset can
    have several). One of the user's good presets, one of their off ones.
- Against the user's 41 good and 92 off presets:
  - Big brightness jumps (a tenth of the whole picture's brightness from one frame to the
    next) tell them apart best: 3 a second or more catches 35 of the off ones and 1 good one
    (2,566 presets in all); 1 a second, 51 off and 4 good; 5 a second, 23 off and none good.
  - Brightness and motion don't: under 0.02 brightness held 3 good and 10 off (854 in all),
    under 0.002 motion 1 good and 4 off. One good preset is black for its first three
    seconds to the made-up beat. Black and still together (under 0.005 and 0.001): 251
    presets, 1 good, 4 off.
  - Load times are the same for both.
- Decided: leave out of "everything" what failed, what has a shader or equations replaced,
  and what jumps 3 times a second or more; dark and still only measured. That leaves out
  2,756 presets, and would have spared the user 36 of their 92 offs.
- YouTube changes title and artist in two signals, so a new song arrives as two
  (" – D.A.N.C.E." then "Justice – D.A.N.C.E."). The 20 seconds between changes covers it.
  It also reports "YouTube on TV" as a title between videos.

### A browser instead of a filter (2026-11-30)

The user on the check's results: what matters is how a preset looks in the end, and that is
hard to judge from a simple measurement; nothing should be left out by one for now. Better
to sort them into buckets. What they had been looking for, as candidates for measuring
later:

- Reactivity: following the music is good; doing something wild on a silent track is not,
  and neither is reacting to every wiggle of the waveform.
- Still parts of the picture, frames around the screen and grids that don't move: on the
  OLED, over a long time, burn-in. The main thing they were watching for.
- Mostly black with nothing interesting going on: a definite no.
- Many move too fast, and would be fine slowed down a lot.
- Discontinuity: sudden changes, steps and randomness, are tiring; fine sometimes if they
  follow the music, too much above some rate.

On "too fast": Milkdrop's motion (zoom, rotation, warp) is a step per frame, so the frame
rate sets the speed. The TV runs at 3840x2160 at 60 Hz (gamescope, "selecting mode
3840x2160@60Hz"), so not faster than a common Milkdrop setup; 30 frames a second is still
worth a try.

Then the user's idea: a browser that runs the presets live in small views, several at
once, each opening full screen and closing again. Looking at many at the same time is the
quicker way to find the good ones. Decided with the user: 4x4 ("the screen is big"),
folder by folder with the likeliest first in each folder, marking with the controller's Y
and X in the grid and through a menu (OK held, for the remote). The check now only sorts:
nothing is left out, and a preset loaded with parts replaced is no longer marked broken
while watching.

Load times from the check, for 16 presets changing at once: median 3 ms, 90th percentile
13 ms, at most 40 ms per preset (mostly compiling shaders). The views load one per frame.

Deployed the same night. The user: "It runs just fine." Each view draws into a framebuffer
of its own size (960x540), not 4K scaled down, so the grid is as many pixels as one full
view; what does grow 16 times is projectM's per-frame and per-vertex equations, on the CPU.

## Woken by itself, then stuck on the shell (2026-11-29)

The user's report: the machine woke without anyone touching it. Then, trying to use
YouTube, the screen switched to the shell, the shell still took YouTube as open, and the
YouTube key and tile did nothing.

**The wake (21:10:47).** The wake interrupt was IRQ 9 (ACPI), and the remote reconnected
within the same second. So the shell rightly took it as the remote's wake: "screen stays
off until a key". 0.9 ms later came "sleep called off" and Active, with no key logged. The
logind resume signal was handled 190 ms later than at the other resumes that day (at
.455 s; .268–.270 s otherwise), and the remote had already connected. *Inferred:*
gamescope's input counter, which moves by itself at every resume, reached us after the
resume signal instead of before it. The `m_suspended` guard only covers the "before"
order. At the four other resumes that day, the ready state held.
Fix: for 1 s after such a resume, activity other than a key press reaching the shell is
ignored while the screen is off. It logs "input … ms after the resume: not taken as a
key", which confirms the cause the next time it happens.

**Stuck on the shell (21:12:24, again at 21:13:36).** The screensaver came over YouTube
(nothing playing, 60 s without input) and ended in the same millisecond, followed by
"Binding loop detected for property frontApp". The chain: Screensaver → `frontApp` 0 →
`BaseLayer::evaluate()`, which runs within `setFrontApp` → `frontAppOnScreen` false, while
gamescope still shows YouTube and the shell isn't focused yet → `counting` false →
`setCounting` ends the screensaver → Active → `frontApp` again, inside its own binding.
QML stopped there, so `frontApp` stayed 0. The shell had the screen with no screensaver,
`shownApp` was still YouTube, and `openYouTube()` returns when YouTube is the shown app.
Home cleared it (`leaveApp()`), after which the tile opened YouTube again (21:12:33).
Fix: counting stops only after 1.5 s with neither the shell nor its app on screen, from a
timer and never within the call. That also lets the screensaver stay over an app: the
hand-over had ended it every time.

Not checked: whether the user was pressing keys in YouTube in the minute before the
screensaver. If they were, the input counter didn't count keys that went to the web app,
which is its own problem.

## Steam in a nested gamescope (2026-11-30)

The question: could the shell own the screen outright, with Steam as one app inside it?
Every fight so far has had the same root: one gamescope, with Steam owning its base layer
list. Steam's menu hangs while a window Steam didn't start is among gamescope's apps;
Steam rewrites the base layer on its restarts and on game starts and ends; and its own
screens come up over ours (log, "Steam unstable"). The idea tested here: the outer
gamescope (the session's, which drives the TV) takes its orders from the shell, and Steam
runs in a gamescope of its own, nested as one window. Tried by hand, nothing installed.

How:

- A nested gamescope with `vkcube` first (`gamescope --backend sdl -W 1920 -H 1080 --
  vkcube`, `DISPLAY=:0`, `SDL_VIDEODRIVER=x11`, as a `systemd-run --user` unit). Its
  window on `:0` (class `gamescope`) tagged `STEAM_GAME=424242` and put first in
  `GAMESCOPECTRL_BASELAYER_APPID`: shown and focused at once, like the shell's apps. The
  shell took 424242 for a running game and left the screen to it.
- Steam: the session's held back with `systemctl --user mask --runtime
  steam-launcher.service` and a stop (the target's `Upholds=` can't restart a masked
  unit; a reboot undoes the mask). Then `gamescope --backend sdl -e --xwayland-count 2
  -W 3840 -H 2160 -w 3840 -h 2160 -- /usr/lib/steamos/steam-launcher`, with the session
  environment (`$XDG_RUNTIME_DIR/gamescope-environment`) minus what belongs to the outer
  gamescope or the session's service:
  - `ENABLE_GAMESCOPE_WSI=1` must go: with it the nested gamescope put the WSI layer on
    its own window, failed in `CreateSwapchainKHR` and waited on a zenity error dialog
    that nothing showed (on `:0`, untagged). Its children get the layer from it anyway.
  - `GAMESCOPE_LIMITER_FILE`, `GAMESCOPE_STATS`, `GAMESCOPE_MODE_SAVE_FILE`,
    `GAMESCOPE_PATCHED_EDID_FILE`, `GAMESCOPE_WAYLAND_DISPLAY`,
    `GAMESCOPE_DISPLAY_DISABLED`: the outer gamescope's. Steam would otherwise set the
    frame limit of the real screen.
  - `NOTIFY_SOCKET`, `INVOCATION_ID`, `MANAGERPID*`, `JOURNAL_STREAM`,
    `SYSTEMD_EXEC_PID`, `MEMORY_PRESSURE_*`: the session service's.
- The window title becomes "Steam Big Picture Mode"; it is tagged and shown as above.

The user's first look:

- Steam's interface there, working with the Steam Controller and the remote.
- Steam's menu opened repeatedly without a lock-up. In the same-window setup it hung in
  6 of 11 openings (log, "Steam unstable").
- A game ran; Steam popped up controller connect/disconnect notices. Steam's
  `logs/controller.txt`: the dongle reported the Steam Controller disconnecting and back
  every 2–4 s, in one burst around 14:52 (the game starting), none after it; about one
  an hour on other days. Not tied to the nesting so far. No input felt lost.
- The performance overlay didn't show. In the session `gamescope-mangoapp.service`
  (outer) draws it, reading `MANGOHUD_CONFIGFILE`, which Steam writes; the nested Steam
  had no such path. Frame data reaches mangoapp from gamescope, so the outer one would
  only see the outer screen's frames. Done instead: the nested gamescope with
  `--mangoapp` (it starts its own), `MANGOHUD_CONFIGFILE` pointing to a file of the
  nested one, and the outer `gamescope-mangoapp.service` stopped during the test. Steam
  then wrote `preset=4` to it.
- It showed, but blinked: mangoapp aborted about every half second ("Permission denied:
  '/proc/<pid>/fdinfo'", an uncaught `ghc::filesystem::filesystem_error`), and the nested
  gamescope's reaper restarted it, 57 times a minute. The pid was the nested gamescope's
  own. `/usr/bin/gamescope` has `cap_sys_nice=eip`, and a process started from a file with
  capabilities isn't dumpable, so its `/proc` entries are closed even to its own user.
  Started by a gamescope with `--mangoapp`, mangoapp reads that gamescope's `fdinfo`; the
  session's mangoapp (started by systemd) evidently doesn't. A copy of the binary under
  `/home` has no capability: run from there, mangoapp stayed up (one process, no
  restarts) and the overlay was steady on the TV (the user). That nested gamescope can't
  raise its own priority.
- Home does nothing in this setup: the shell doesn't take the screen from a running game.
  A real design would give the shell the nested Steam as an app.
- Input latency and smoothness: no reference; a benchmark (Cyberpunk 2077) in both setups
  is next.

Benchmark, normal setup (after the update to 3.10.1, 4K120, VRR off): Cyberpunk 2077 2.5,
built-in benchmark, 3840×2160 render, custom preset with high textures, no ray tracing, no
frame generation. Results and frame times in
[`docs/benchmarks/2026-11-30-cyberpunk/`](benchmarks/2026-11-30-cyberpunk/).

| Run | VRR | Window | Average | Min | Max | Frame times |
|---|---|---|---|---|---|---|
| `normal-novrr` (16:05) | off | borderless | 34.81 | 29.92 | 40.14 | 25.0 or 33.3 ms only |
| `normal-vrr` (16:35) | on | fullscreen | 35.47 | 32.30 | 39.58 | spread 24–33 ms |
| `nested-vrr` (16:43) | on | fullscreen | 31.46 | 28.62 | 35.30 | spread 27–38 ms |
| `nested-vrr-nooverlay` (16:52) | on | fullscreen | 35.08 | 31.96 | 38.94 | spread 24–35 ms |
| `nested-vrr-nodcc` (16:58) | on | fullscreen | 34.88 | 31.77 | 38.78 | sd 1.7 ms |
| `nested-vrr-r480` (17:04) | on | fullscreen | 34.76 | 31.84 | 38.61 | sd 1.7 ms |
| `normal-vrr-2` (17:10) | on | fullscreen | 35.34 | 32.14 | 39.24 | sd 1.7 ms |
| `nested-vrr-r480-immediate` (17:18) | on | fullscreen | 34.71 | 31.65 | 38.47 | spread |
| `nested-tvvrroff-1` (17:23) | off (TV) | fullscreen | 34.85 | 29.93 | 40.15 | 25.0 or 33.3 ms only |
| `nested-tvvrroff-2` (17:28) | off (TV) | fullscreen | 33.76 | 29.92 | 40.14 | 25.0 or 33.3 ms only |

All FSR 4 on Auto. Nested: Steam in a nested gamescope 3.17 (the 3.10 one, a copy without
the capability), `-w/-h/-W/-H` 3840×2160, `-r 120` (without it the nested gamescope paces
at 60 Hz, a 16.67 ms refresh cycle in the `vkcube` test), `--mangoapp`; VRR on in the outer
gamescope (`GAMESCOPE_VRR_FEEDBACK` 1).

Nested is about 11 % slower (31.46 against 35.47 average). The overlay showed the nested
gamescope, not the game: "GAMESCOPE 236 FPS" with frame times of 5.8–11.7 ms
(`nested-vrr/results.jpg`). So the nested gamescope composed its 4K picture about 236
times a second, twice the screen's 120 Hz, while the game delivered about 31; that GPU
work is the likely cost. The user also saw artifacts over the top part of the screen
during the run. *Inferred:* tearing, the nested gamescope's frames reaching the outer one
out of step. Its own window goes through the outer Xwayland as a plain X11 Vulkan
swapchain, since `ENABLE_GAMESCOPE_WSI` had to be off for it (see above).

The user corrected that: not tearing but random noise scattered over the top part, the
same as they get on their own desktop after some minutes of Wayland. Next run
(`nested-vrr-nooverlay`, 16:52): no `--mangoapp`, and `vk_xwayland_wait_ready=false` kept
from the nested gamescope itself (only Steam and its games get it, through `env` in front
of the launcher). Average 35.08, min 31.96, max 38.94, frame times spread 24–35 ms: within
about 1 % of the normal setup. So the 11 % was the overlay, which made the nested gamescope
compose 4K again for every update, not the nesting. gamescope has no option that caps a
nested instance's own composing (`-r` and `--framerate-limit` pace the client).

The noise stayed, and gamescope's screenshot of the same moment is clean. The screenshot
is composed by reading the buffers with the GPU, while the screen may get the nested
picture by direct scanout. *Inferred:* the display engine misreads the nested buffer's
compression (DCC); the GPU reads it right. Next test: `RADV_DEBUG=nodcc` for the nested
gamescope only (`env -u RADV_DEBUG` in front of the launcher).

With it (`nested-vrr-nodcc`, 16:58): the noise was gone (the user). Average 34.88, min
31.77, max 38.78. Instead, a subtle flicker of the whole screen. The game's own pacing is
the same in all three VRR runs (mean frame time 28.2 / 28.5 / 28.7 ms, standard deviation
1.7 ms, mean change from one frame to the next 0.5–0.6 ms), so the flicker comes after the
game. *Inferred:* the nested gamescope passes frames on at its own 120 Hz ticks (`-r 120`),
so with VRR the TV gets intervals of 25.0 or 33.3 ms jumping between the two instead of
the game's own 26–31 ms, and an OLED's brightness shifts with the VRR interval. The user didn't notice flicker in
the normal VRR run, but wasn't looking for it.

With `-r 480` (`nested-vrr-r480`, 17:04; the nested gamescope composes only when a new
frame comes, so a faster tick costs nothing): average 34.76, min 31.84, max 38.61, mean
frame time 28.8 ms, sd 1.7 ms. Less flicker: none seen during the run, still some on the
dark, nearly still screens (the black screen before the benchmark, the results screen).
That is what LG OLEDs are known for under VRR when a dark picture's refresh interval keeps
changing; the normal setup is to be looked at on the same two screens.

Back in the normal setup (`normal-vrr-2`, 17:10; Steam unmasked and started,
`gamescope-mangoapp.service` started again; VRR stayed on): average 35.34, min 32.14, max
39.24, mean frame time 28.3 ms, sd 1.7 ms. The same flicker on the same two screens ("one
frame out of many just brighter", the user): it is VRR on this TV, not the nesting. The
user found it slightly less with the nested `-r 480` setup than in the normal one.

Then nested again with `--immediate-flips` added (`-r 480`, `nodcc`, no overlay):
`nested-vrr-r480-immediate` (17:18) 34.71 / 31.65 / 38.47, frame times spread; the flicker
was still there, so `--immediate-flips` doesn't help with it. The user
then turned VRR off on the TV's side: the TV dropped off HDMI and came back (gamescope:
"cannot find any connected connector", then HDMI-A-1 again at 4K120), and
`GAMESCOPE_VRR_FEEDBACK` read 0 while `GAMESCOPE_VRR_ENABLED` stayed 1. Runs
`nested-tvvrroff-1` (17:23) 34.85 / 29.93 / 40.15 and `nested-tvvrroff-2` (17:28) 33.76 /
29.92 / 40.14, every frame 25.0 or 33.3 ms again. No flicker with VRR off (the user). So
the flicker is VRR on this TV; without VRR the average is about the same, but the game
alternates between 40 and 30 FPS.

With VRR on again (on the TV and `GAMESCOPE_VRR_ENABLED` 1), the user looked at the shell
and YouTube: the whole interface flickers. Decided: VRR is unusable with this TV, and stays
off. Set off on the machine's side (`GAMESCOPE_VRR_ENABLED` 0); Steam offers no switch, so
nothing else turns it on.

Where the nesting stands after this:

- Steam's menu didn't hang in it (in the same-window setup it hung in 6 of 11 openings).
- It costs about 1 % (35.08 / 34.88 / 34.76 nested against 35.47 / 35.34 normal), as long
  as the nested gamescope only composes when the game delivers a frame. The overlay drawn
  inside it made it compose 4K at every update and cost 11 %.
- It needs, for the nested gamescope itself: no `ENABLE_GAMESCOPE_WSI` (it fails on its
  own window); no `vk_xwayland_wait_ready=false`; `RADV_DEBUG=nodcc` (or the screen shows
  noise); `-r 480` rather than the screen's 120, so frames pass at the game's own pace
  under VRR; and, for its `--mangoapp`, a binary without `cap_sys_nice`. Steam and the
  games inside get the session's environment as before. The outer gamescope's own pieces
  (frame limiter file, stats pipe, saved modes, VRR) are ours to drive; the nested Steam
  can't reach them.
- Not looked at: HDR through the nesting, input latency, Steam's own settings that act on
  the outer screen (resolution, refresh, VRR), and the shell giving the nested Steam the
  screen as an app (Home did nothing while it ran).

An earlier run (16:02, FSR 2) was interrupted by the Steam Controller dropping out
(`controller.txt`: disconnected at 16:04:06, back at 16:04:08) and is left out. That was
in the normal setup, so the dongle's dropouts are not the nesting's doing.

Every frame took 25.0 or 33.3 ms (±0.1): 3 or 4 refreshes at 120 Hz. With VRR off,
gamescope shows each frame on the next refresh, so the game runs at 40 or 30 FPS and the
average falls between them; the GPU's own pace is hidden. A comparison needs VRR on.

VRR on 3.10.1: Steam showed no VRR switch anywhere (Settings, Quick Access, after Steam
restarts and the TV's settings changed), although the connector has `vrr_capable` 1, the
root has `GAMESCOPE_VRR_CAPABLE` 1, and `STEAM_GAMESCOPE_VRR_SUPPORTED=1` is in the
session's environment. `gamescopectl adaptive_sync 1` did nothing visible. Setting the
root property by hand did: `xprop -root -f GAMESCOPE_VRR_ENABLED 32c -set
GAMESCOPE_VRR_ENABLED 1`, after which `GAMESCOPE_VRR_FEEDBACK` read 1. Steam may write
the property again (a restart, its settings). Also seen: `GAMESCOPE_FPS_LIMIT` 60 on the
root while the mode was 4K120.

Why 4K60 and not 120: gamescope's `ValidRefreshRates` was 60, and its mode list
(`~/.config/gamescope/edid.bin.modes`) stops at 4K60, 2560×1440@120 and 1080p120. The
TV's EDID (`edid-decode /sys/class/drm/card0-HDMI-A-1/edid`) does announce VIC 118
(3840×2160@120) and 117 (@100), VRR 40–120 Hz, FRL up to 12 Gbps on 4 lanes and DSC 1.2a,
but no 4:2:0 capability for those modes, and a maximum TMDS rate of 600 MHz. 4K120 needs
1188 MHz, so FRL, which SteamOS 3.9.5 doesn't drive on this machine (the kernel log only
has "DP-HDMI FRL PCON supported"). Valve added HDMI 2.1 FRL, VRR and ALLM for AMD in
SteamOS 3.10, on the Preview channel so far
(https://www.digitalcitizen.life/steamos-3-10-0-preview-adds-hdmi-2-1-support-linux-kernel-7-3-and-major-graphics-improvements/).
The "4K30" of the earlier note was before "HDMI Ultra HD Deep Colour" was on: the EDID
now goes to 4K60 with TMDS. Decided: the user switches gabecube to the Preview channel
in Steam's settings; the benchmark of both setups runs after it, at 4K120.

## Steam crashed under a running game (2026-11-30)

After the benchmarks, with Cyberpunk on its results screen in the normal setup, the Steam
Controller disconnected (the user), and nothing took input any more. Steam's client had
crashed at 17:48:25: `systemd-coredump`, "Process 29045 (steam) dumped core", in a thread
inside `steamclient.so`, then two asserts "stalled cross-thread pipe" at 17:48:34. Steam's
`logs/controller.txt` has nothing after 17:44:49. The game kept running and kept the
screen (`GAMESCOPE_FOCUSED_APP` 1091500), and `steam-launcher.service` still read active,
because its wrapper (`steam`, in `do_wait`) waits on the launched game. Nothing restarts
Steam in that state. Without Steam, the Steam Controller has no gamepad (Steam Input is
Steam), and the shell doesn't take the screen from a running game, so Home on a Joy-Con
(17:55, twice) did nothing.

Recovered from SSH: `systemctl --user restart steam-launcher.service`. Steam came back,
the game's ID left the base layer and the shell took the screen. The game itself survived
in the background (reaper, Proton, `Cyberpunk2077.exe`), ended with `kill`.

Earlier: the shell and the controller service had been redeployed at 17:40 (the SteamOS
3.10 rebuild). Whether the controller's disconnect caused the crash or followed it isn't
known. *For the design:* when Steam dies under a game, the machine needs a way out that
doesn't depend on Steam: the shell could notice Steam is gone and take the screen back.

## SteamOS 3.10 and a toolchain for it (2026-11-30)

The user moved gabecube to the Preview channel for HDMI 2.1 FRL (4K120). It updated from
3.9.5 to 3.10.1 (build 20261116.100), kernel 7.3.1-valve3: glibc 2.44, GCC 16.2.1, Qt 6.12.0
(base, declarative, multimedia, quick3d; Qt WebEngine still 6.11.3), SDL3 3.4.18, FFmpeg
9.0.2 (`libavcodec.so.63`), Boost 1.92.0, libbluray 1.5.1 (`.so.4`). OpenAL is no longer
installed. `holo-keyring` 20250801-3 has the same keys as 3.9's. The repositories are
`jupiter-3.10`, `holo-3.10`, `core-3.10`, `extra-3.10` and `multilib-3.10`.

- Eden and Jellyfin Desktop stopped starting: `ldd` found no FFmpeg 62 libraries (both),
  no Boost 1.91 `filesystem`/`context` (Eden), no `libbluray.so.3` and no `libopenal.so.1`
  (both through Jellyfin's bundled libmpv). The shell, the web app, the visualizer and the
  controller service still found everything: they use Qt and SDL, whose sonames didn't change.
- New image `toolchains/steamos-3.10`, made like 3.9's with the 3.10 repositories:
  `verify.sh` 360 shared packages, all versions equal to gabecube. Image
  `sha256:391d0f29…`, archived as `toolchains/archive/steamos-3.10.tar.zst`.
- `openal` (1.25.2) is still in `extra-3.10` and the repositories' mpv links it, so it goes
  into Jellyfin Desktop's `lib/` with the other packages SteamOS doesn't install.
- All parts point at the new image and require Qt 6.12. All six build in it; the shell,
  controller service and web app without warnings, the visualizer with three, all in
  libprojectM's own code. Every program and every bundled library resolves on gabecube
  (checked from a copy in `/tmp`, before deploying).
- Deployed all six at 17:40. Eden started from its service loaded Ring Fit (RomFS patched,
  5.5 GB resident, no errors in its log) and the shell gave it the screen
  (`GAMESCOPE_FOCUSED_APP` 0x7E000004). The user then played Ring Fit with the Ring-Con
  and played a video in Jellyfin Desktop: both work.

## The shell takes the screen back when Steam dies (2026-11-30)

Follows "Steam crashed under a running game". Decided with the user: the shell asks before
ending the game, rather than ending it by itself. Tested with The Witness (210970, Proton
11.0), Steam's client ended with `kill -KILL`:

- The game's processes: Steam's `reaper` (`SteamLaunch AppId=210970`) and 17 more with
  `SteamAppId=210970` in their environment (`steam-runtime-launch-client`, `srt-bwrap`,
  `pv-adverb`, Proton's `python3`, `wineserver`, Wine's services, the game). Nothing of
  Steam's own matched.
- The shell took the screen 10 s after the client ended. "End the game and start Steam
  again" ended all 18 in 3 s and restarted `steam-launcher.service`. A new client was up
  within a second.
- First version: when the new client appeared, the shell stepped aside for the game's ID
  that was still in the list (the game already gone), so Steam's screen could show for
  ~3 s until Steam rewrote the list. Now only "Back to the game" steps aside.
- Without Steam, the Pro Controller neither reaches the game nor the shell: Steam starts
  games so that they read only its virtual pads, and the shell read only those too. The
  shell now reads the controller service's pad directly while Steam is gone. The game
  can't be helped.
- The remote's Home doesn't reach the shell over a Steam game: games run on the second X
  display (`:1`), and the shell grabs Home on `:0` only. The controllers' Home goes over
  D-Bus and works. (Same reason Home never works over Steam games.)
- The shell restarted (deploy) while Steam was gone: it hadn't seen a client alive, so it
  never counted Steam as gone. Now it does a minute after starting without one.
- The game's tile with Steam gone ran `steam steam://rungameid/210970`, which started a
  second Steam: in desktop mode (no `-gamepadui`), inside `tvshell.service`, and the
  running game got the screen back. Cleaned up from SSH (ended that cgroup's processes,
  restarted `steam-launcher.service`). The shell no longer launches games without a
  running client; over a game whose Steam is gone, its tile goes back to it.
- Aftermath of that second Steam: after the cleanup, Steam's own client restarted itself
  twice "by request" (19:52:47, 19:53:35; `BVerifyInstalledFiles: steam.sh is 28419 bytes,
  expected 28466` in between). On the third start it opened its first-time setup
  ("OOBE Store", no `SetOOBEComplete`), behind the shell, and two minutes on the language
  page later it turned on its screen reader by itself ("Auto-enabling screen reader on page
  /oobe/1/language", `orca.service`), which started talking. `~/.steam/registry.vdf`,
  rewritten at 19:53, held only `language`, `GamescopeEnableAppTargetRefreshRate2`,
  `SteamPID` and `ClientLauncherType`: the rest of Steam's settings there were gone.
  *Inferred:* the desktop-mode Steam, or ending it, left the file like that. Stopped
  `orca.service` from SSH; the setup itself is the user's to go through.

## The shell over a running Steam game: input (2026-11-30)

For Home over games. The Witness (210970) running; the shell put in front of it by hand
(`GAMESCOPECTRL_BASELAYER_APPID` 2113929217 first, `GAMESCOPE_FOCUSED_APP` followed):

- The Steam Controller still drove the game: it kept getting the stick and the buttons
  while the shell was in front. The shell's log has the same presses (Steam's virtual pad
  reads the same for both), but the user saw no reaction in the shell. Steam Input decides
  by its own idea of what runs, not by gamescope's focus.
- The remote's Home over the game: a passive grab on the root window of `:1` (the game's
  Xwayland) got every press and release (keycode 180, as on `:0`). Without it, nothing has
  the key there.
- The Joy-Cons' Home reached the shell over D-Bus as always ("Home on a Joy-Con"); the
  shell does nothing with it over a game, as designed so far.
- Freezing the game instead: SIGSTOP to its 18 processes (found as `SteamWatch` finds
  them), then the shell in front. The shell took the controller (opened an album, started
  YouTube and the visualizer, which couldn't come in front: the shell doesn't claim the
  screen over a game). After SIGCONT and the game back in front, nothing of those presses
  showed in the game.
- Afterwards the Pro Controller didn't move The Witness; the Steam Controller and the
  remote's arrows did. Steam still turned the Pro Controller's presses into its second
  virtual pad ("X-Box 360 pad 1", read from SSH); the Steam Controller is pad 0, and the
  game has both open (`winedevice.exe`). *Inferred:* The Witness only follows the first
  pad. But the user had moved it with the Pro Controller earlier on: whether the freeze
  had a part isn't settled. The user's take: the game follows only the gamepad that
  connected first.
- Built that way (decided with the user: all of the shell's keys over games, the game
  frozen while the shell is in front): the remote's keys grabbed on `:1` too, the game
  frozen on Home, YouTube, Netflix, Power and the power dialog. Tried with The Witness:
  Home, YouTube over the game and back, Power off and on, Steam's menu over the frozen game
  (it runs again under the menu); each freeze and thaw reached all 18 processes. Owning all
  input instead, so a game could keep running behind the shell, is left for later.

## Steam Remote Play shows the shell (2026-11-30)

With The Witness paused behind the shell, the user connected to gabecube with Steam Remote
Play from the workstation. Steam streams gamescope's whole picture (PipeWire capture,
`CDesktopCapturePipeWire`, 21:12:51), so the shell came along, and YouTube over it
(21:13:22): the shell was usable from the workstation. The remote side's controller arrived
as one more "Steam Virtual Gamepad", which the shell reads like the others. The user had
a few hiccups while connecting, and thinks Steam tried to reach the frozen game's
processes. Steam's log from those minutes shows no error or timeout about the game.
*Unverified:* Steam's features that talk to the running game (Remote Play, its overlay)
may stall on a frozen one.

Also from that evening: Power pressed a few times over the game, and at 21:02:33 the shell
took it as held and opened the power dialog. The press at 21:02:32 (on `:0`, the shell in
front) turned the screen on, which sent the user back into the game at once; the focus
moved to `:1`, the release went there, where no grab was active, and after 800 ms the
press counted as held. Handing the screen to the game now ends a Power press under way.

## The TV stayed off after a resume (2026-12-01)

22:14:29 the remote woke the machine; a key at 22:14:30 turned the screen on and TvPower
sent cecd's `Wake` once, about a second after the resume, while gamescope was still setting
the HDMI output up again ("selecting connector HDMI-A-1", "drmModeAtomicCommit: Cannot
allocate memory"). The TV stayed in standby. Nothing tried again: the shell took the TV
for on, and Home pressed four times (22:16–22:17) sent nothing, the screen being on already.
cecd's "TV did not respond to wake immediately" is no clue: it logs that at every wake (112
times in three days), the working ones included.

A working wake, recorded at 22:29 (connector state from sysfs, cecd's addresses, and Give
Device Power Status through cecd's `SendReceiveRawMessage`, answered `90 00` on, `90 01`
standby):

- 22:29:23.4 `Wake` sent. Before it: `HDMI-A-1` connected, disabled, DPMS off; physical
  address 3.0.0.0; the TV answers standby.
- 22:29:24.4 the connector reads disconnected (enabled, DPMS on), gamescope "cannot find any
  connected connector"; 22:29:25 cecd loses its physical address (65535) and logical
  address. The TV answers nothing.
- 22:29:32–35 the address and the connector are back; 22:29:36.7 the TV answers on.

So a TV coming on takes about 13 s, 10 of them without a link, and can't be asked meanwhile.
The machine's side of the link (connector connected, cecd with its addresses) is there in
standby, so a wake can wait for it. Decided with the user: a wake waits for the link, is
checked, and is sent again while the TV stays in standby.

Deployed 2026-12-02 and used through the day: two resumes woken by the remote (08:30, 11:00),
one wake from screen off (11:19) and the shell's start-up. After a resume the link was
there 1.3 s after the wait began; every wake took one `Wake`, the TV reporting on 12.4–13.7 s
after it (1.6 s at start-up, the TV on already). No wake has needed sending again yet.

## Clock and weather (2026-12-02)

Asked for by the user: a clock, the weather now for Blackeberg, and a weather place for
Blackeberg, Södermalm and Upplands Väsby with a graph like yr.no's detail graph (without
pressure; the next two days on about 40 % of the width).

- Source: MET Norway's Locationforecast 2.0, `complete`
  (https://docs.api.met.no/doc/locationforecast/datamodel), the data behind yr.no. MET's
  terms (https://developer.yr.no/doc/TermsOfService/): identify with a User-Agent naming
  the program and a contact, at most 4 decimals in coordinates, respect `Expires`, use
  `If-Modified-Since`, spread requests at random minutes, credit the data (CC BY 4.0).
  The User-Agent `GabeTV github.com/Dethware/GabeTV` was agreed with the user.
- One request for Blackeberg at 16:16 UTC: `200`, `Expires` 31 minutes later, the forecast
  made at 15:29 UTC; 87 time steps, hourly up to 23:00 UTC on the third day (56 h), then
  every 6 hours at 00/06/12/18 UTC to 10 days out. The hourly steps carry `next_1_hours`
  (symbol, precipitation with min and max), the 6-hourly ones `next_6_hours`, back to back.
  Present in every step: temperature with its 10th/90th percentile, dew point, humidity,
  wind with its percentiles and direction, clouds high/middle/low; fog only in the hourly
  part.
- Icons: yr's SVG symbols from https://github.com/metno/weathericons (MIT), one per symbol
  code. Qt 6.12's SVG renderer draws them right (checked offscreen with the host's Qt).
- Coordinates from the GeoNames list the shell already has (`shell/make-places.py`):
  Blackeberg 59.3486, 17.8791; Södermalm 59.3128, 18.0758; Upplands Väsby 59.5184, 17.9113.
- Decided with the user: time and weather in the top bar, Settings shrunk to a cog beside
  them; time and weather on the screensaver too, never still for long (OLED); the dew point
  left out, humidity kept, the rest kept until it's seen on the TV.
- The graph was first looked at offscreen with the host's Qt 6.12 (a test program with the
  weather module) before it went to the machine: grid labels of neighbouring panels ran
  into each other (now inset), and hourly symbols past the two days crowded into the
  6-hourly ones (now every 6 hours, in step with MET's stretches).
- After the first look on the TV, the user asked for panels framed apart with their names,
  one temperature scale for all three places, and the clouds as yr.no draws them. How yr
  does it, read from its page's SVG
  (https://www.yr.no/en/details/graph/2-6620801/Sweden/Stockholm%20County/Stockholm%20Municipality/Blackeberg):
  four clip paths over one row, one per layer, each from its own top edge down to the
  stack's common bottom, drawn high, middle, low, fog in that order with a pattern each
  (diagonal lines 3, 4 and 5 px apart, getting thicker and darker from high to low; fog
  as rounded horizontal dashes). The stack is centred on the row, each layer a quarter of
  the row at 100 % (at 16:00: high 100, middle 100, low 100, fog 0 gave edges at 0.125,
  0.375, 0.625 and 0.875). Ours draws the same stack, hatched in JS: a `ShapePath` filled
  from a tiled, layered image (`fillItem`) drew nothing in an offscreen test.
- A slip on the way: during the first layout the graph's height went to hundreds of
  millions of pixels (the symbol size from a negative width), and the hatching looped over
  it for half a minute. Sizes are now kept sane until the layout has settled.
- The detailed part first ended 48 hours from now, mid-day, marked with a line of its own;
  the user asked what that line was. Decided with the user: whole days on one scale or
  the other, never a day split. The detailed part ends at a local midnight: after tomorrow
  in the morning, after the day after tomorrow from noon on. MET's hourly steps reach
  about 56 hours ahead, so in the evening the last detailed hours fall back to 6-hour
  steps; the scale doesn't change for that.

## Screensaver texts move between the sides (2026-12-02)

- Seen on the TV: over photos, the time and the date looked fixed. They moved every 5
  minutes, by at most 64×48 px. The one movement that showed was the date sliding up or
  down when a photo had a place line and the next didn't; the user liked that.
- Decided with the user: the texts slide off while fading out and slide in elsewhere,
  fading in. The first version went anywhere along all four edges with 1.5 s each way;
  seen on the TV, the user asked for a slightly faster fade (now 1 s) and only the left and
  right sides: top, middle or bottom, with a small random nudge up or down (up to 80 px).
- They move with a photo, at most once a minute (the photo default is 15 s, and moving the
  time on every photo would be restless). The time goes to another slot, the date to one
  on the other side, so they never meet. Without photos the dimmed clock moves the same
  way every minute, in the same slots rather than anywhere on the screen.
- Seen on the TV in that version: the date and place on the left with the place still
  aligned right, and once a date cut off ("19 Ap"). The lines were aligned with a
  conditional anchor; undoing an anchor leaves the item where it was, so after a turn on
  the right side the lines kept their offset, and the date's layer (sized to the block)
  cut off what stuck out. They are now placed by `x`. Also the date sometimes slid off and
  came back to nearly the same place (same side, same row, another small nudge), which
  looked like a mistake; it now always goes to another slot.

## Steam's menu hang, captured (2026-12-03)

Reported by the user on 12-02: a hang at 16:09:46, opened from the shell, with the watchdog
on. It lasted about 36 s, because the watchdog ended one process at 16:10:01 and another at
16:10:22. `GPU process exited unexpectedly: exit_code=9` came at the first kill, and Steam
rebuilt its interface in software mode. Steam was not nested: the nested gamescope of
11-30 had only been tried by hand.

The setup: Steam restarted fresh (01:15, GPU mode) and the watchdog stopped. A capture
script ran on gabecube: `~/steam-hang-tools/hang-stacks.py`, kept there with its recording
in `stacks-1203-012019/`. After 4 s with a web helper at 85 % or more of a core, it records:
- 10 rounds of `eu-stack -m --sysroot=/proc/PID/root` over the busiest threads;
- then 3 s of `strace -xx` on the busy browser and client threads;
- X's input focus, sampled 20 times;
- the processes' sockets and X's extension opcodes.

`ptrace_scope` is 0 on SteamOS, so this needs no root. The user opened Steam's menu over
the shell again and again.

What happened, from the shell's journal:
- 01:20:15.58: "Steam opened its menu", and the shell released the screen.
- 01:20:15.717: Home on the remote. The shell claimed the screen back, 137 ms after the
  menu opened.
- 01:20:15.9 to 01:20:18.2: Home again, about every 200 ms, with no further effect.
- 01:20:19: the capture started.

The hang on 12-02 had no Home press after the menu opened. So a quick Home is not needed
for it.

**The processes during the hang:**
- A page process (renderer, pid 70304): 99 % on its main thread.
- The GPU process: 94 %, always in `GL_TexSubImage2D`, uploading textures into Mesa.
- Steam's browser process: 76 % on its main thread, in libxcb.
- Xwayland: 36 %.
- Steam's client: 23 %.

**The browser fought over X's input focus.** Decoded from its X connections over 3 s:
- It sent 825 `SetInputFocus`, about 275 a second. They alternated between two of its
  own windows:
  - `0x1600012`, 615×2161 at the left edge: Steam's menu;
  - `0x1600006`, a full-screen window.
  
  Both are override-redirect, `_NET_WM_WINDOW_TYPE_NOTIFICATION`, `STEAM_GAME` 769. Each
  sits in a managed parent of the same size (`0x1600011`, `0x1600005`).
- After each one came FocusOut and FocusIn, as X events and as XInput2 events.
- It sent 586 each of `UngrabPointer`, `UngrabKeyboard`, `XIPassiveUngrabDevice`, plus
  2930 XKB requests.
- gamescope rewrote its focus properties on the root window about 70 times a second:
  `GAMESCOPE_FOCUSABLE_APPS`, `…_WINDOWS`, `…_FOCUSED_APP`, `…_FOCUSED_WINDOW` and the
  three `…_FOCUS_DISPLAY` atoms.
- Steam's client read them back each time (920 `GetProperty`), and that was all it did on
  X.
- X's focus, sampled every 250 ms, was on Steam's menu, on the shell (`0x600011`) and on
  Big Picture's window (`0x2000035`) in turn.

**The page kept spinning after the fight stopped.** From 01:20:27 the focus stayed on the
shell, and the browser, Xwayland and Steam's client went idle. The page process stayed at
100 % until Steam was restarted (01:23). Its main thread was in the same place in all 16
samples, both during the fight and after it: a deep recursion (two frames repeating more
than 20 times) under the same chain from the message loop. That is Blink walking its
document tree, a rendering lifecycle update (style, layout or paint). It is not V8: there
were no JIT frames. libcef has no symbols, so the step can't be named. This matches 11-28,
where no root property changed during a hang: that was likely this second phase.

So the hang has two parts:
1. A focus fight between Steam's two override-redirect windows, with gamescope and the
   shell's window in the middle. This time the shell claimed the screen during it.
2. The page is left rendering without end.

### The second capture (01:28 to 01:34)

The setup was the same, plus one more recorder: gamescope's focus properties and the base
layer, each change timestamped (`xprop -root -spy` through `focus-spy.sh`, log in
`focus-spy-2.log`). The user went round a cycle: the Steam button on the controller, B,
then Home on the remote.

- From 01:29:38: Quick Access opened and closed 30 times over Big Picture. No focus burst,
  no hang.
- From 01:31:56 to 01:33:41: the cycle 70 times, about one every 1.3 s.
  - Home: the shell claimed the screen.
  - 0.4–1.1 s later, the Steam button: "Steam opened its menu", and the shell released
    the screen.
  - B closed the menu. The shell logs nothing for that.
- **Every claim set off a burst of focus writes.** After the shell took the screen,
  gamescope rewrote its focus properties every frame with the same values: about 100
  writes in the first half second, with or without the menu having been open just
  before. Otherwise there were a few writes a second. The burst is a short focus fight
  that settles by itself.
- The last cycle:
  - Home at 01:33:41.25;
  - the menu opened at 01:33:41.75, 0.49 s later, with the burst likely still running
    (106 writes in that half second);
  - gamescope's properties were quiet from 01:33:41.8 on, Steam focused;
  - Steam didn't settle, and the capture started at 01:33:45.
  
  Many earlier openings came as soon after Home and didn't hang.
- **This time the fight was Steam's alone.** Over 3 s, Steam's browser sent 1258
  `SetInputFocus`, about 420 a second, alternating between its menu (`0x1600012`) and
  its full-screen window (`0x1600006`). Before each one it sent `QueryTree`,
  `GetWindowAttributes` and `GetProperty`. gamescope's focused app stayed Steam, and it
  wrote nothing.
- X's focus, sampled every 250 ms, alternated between Big Picture and the menu.
- The page, browser and GPU processes were each at 100–120 % of a core. The page
  process had grown to 2 GB when Steam was restarted at about 01:36. The page's stacks
  are as in the first capture.

So the fight doesn't need gamescope once it has started. Both captures, and 12-02 16:09,
began with Steam's menu opening over the shell. The shell then releases the screen, and
the focus moves from the shell to Steam right as the menu comes up. Once it doesn't
settle, Steam's two windows keep taking focus from each other.

The release can't be the whole story, though: menus opened from inside Steam hung too
(11-22 21:31, 11-28 12:58). The shell's window was there each time, a focusable app that
Steam didn't start. With the shell as a Steam game (the placeholder shortcut, 11-28), no
menu hung.

Still open:
- How gamescope picks the X focus with Steam's override-redirect windows and an app that
  Steam didn't start, and why Steam's windows lose it. gamescope's source is public.
- What Steam's full-screen window `0x1600006` is.
- Whether the page's loop starts the fight or follows from it.

### gamescope's focus rules, read from its source (2026-12-03)

Read from gamescope 3.17.0, `src/steamcompmgr.cpp`
(https://github.com/ValveSoftware/gamescope). gabecube runs `3.17.0-3`, which reports
itself as "3.17.0+", so Valve's build may differ in places.

- **Which window is in focus.** Under Steam's control, gamescope takes the first app in
  `GAMESCOPECTRL_BASELAYER_APPID` that has a window, and focuses that app's window. The
  candidates are visible windows with a game ID (`STEAM_GAME`) or Steam's own. With the
  shell in front that is the shell's window; once it steps aside, it is Big Picture.
- **Steam's menu windows can only be "override" windows** (dropdowns over the focused
  window). An override-redirect window qualifies only if it comes from the same process
  or the same app as the focused window. So with the shell focused, Steam's menu windows
  don't count. With Big Picture focused, both do. When both qualify, gamescope ranks
  them. "Full-screen" there means `_NET_WM_STATE_FULLSCREEN`, not the size. Both skip
  the taskbar and neither has that flag, so they tie, and among dropdowns the more
  recently mapped one wins.
- **Keyboard focus** goes to the focused window, not the override. If the focus is
  already on a subwindow of the same top-level window, gamescope leaves it there.
- **gamescope takes the focus back.** When its keyboard window gets a FocusOut and the
  focus went to another top-level window it knows, gamescope sets the focus back
  (`XSetInputFocus`). It does the same when the focus dropped to None. It does this
  after each batch of X events, and writes no property while doing so. So the property
  recorder can't see it, and it may have gone on unseen while gamescope's properties
  were quiet in the second capture.
- The full re-evaluation (focus, override, `_NET_ACTIVE_WINDOW` and the
  `GAMESCOPE_FOCUS*` properties) runs whenever something marks focus dirty. The bursts
  of about 100 property writes after each claim are such re-evaluations, every frame.

*Inferred from this, then refuted by the third capture below:* Steam's browser puts the
keyboard focus on its menu, gamescope pulls it back, and Chromium answers with its other
window.

To see who sets the focus, a recorder now exists:
`~/steam-hang-tools/focus-record.py` on gabecube. It uses X's RECORD extension through
libXtst, needs no root, and logs:
- every client's `SetInputFocus`, with the client's resource base (`0x1600000` made
  `0x1600012`);
- every FocusIn and FocusOut that X delivers.

gamescope itself can't be traced as deck: it holds capabilities, so `/proc` and ptrace
are closed to deck.

### The third capture: who sets the focus (01:50 to 01:54)

The same cycle by the user: the Steam button, B, Home. The menu hung **on B**, as it
closed, after the menu had opened over the shell at 01:51:29.5.

The recorders started at 01:50:41 died 4 s later: they were in the ssh session's scope,
which ends with the session. The first two runs only lived because their ssh command
never returned. Captured by hand once the user reported the hang:
- stacks at 01:52:00, the same as before;
- the focus recorder from 01:52:20 to 01:53:25, 950,000 lines, kept as
  `focus-record-hang.log.gz`;
- the two windows' properties.

**Only Steam's browser sets the focus.** Over 65 s, client `0x1600000` sent 266,000
`SetInputFocus`, about 4,000 a second, alternating between `0x1600012` and `0x1600006`.
No other client set the focus once. gamescope (client `0x200000`, which made the
`steamcompmgr` window) only received the FocusIn and FocusOut events.

**What the windows are:**
- Both are Chromium popups: `WM_WINDOW_ROLE "popup"`, override-redirect,
  `_NET_WM_WINDOW_TYPE_NOTIFICATION`, `STEAM_GAME` 769, from the browser's process.
  Neither carries `STEAM_OVERLAY`.
- Each sits inside a holder window (`0x1600011`, `0x1600005`, not override-redirect).
- The holders are children of Big Picture's window (`0x2000035`), not of the root.
- So to gamescope the focus never leaves Big Picture's top-level window, and its FocusOut
  check ("focus stayed within the same toplevel") has nothing to correct.
- The full-screen popup is 3840×2160, the menu popup 615×2161.

So the fight is inside Steam: two of its popups take the keyboard focus whenever the
other has it. gamescope and the shell take no part once it runs. From the earlier
captures, it starts when the menu opens or closes. What lets it start is still only
known from the record: it has only been seen with the shell's window there.

The recorder had a bug on the way: its SIGTERM handler could never run while libXtst
blocked, so `timeout` didn't end it. It now has no handler.

### Steam updated itself (01:53)

The Steam restart that ended the third hang (01:53:44) installed a new Steam client: its
"installing update" window showed on the TV. The client build went from 1795567705 (the
build in all three captures) to 1796257707, with the updater built 12-03 00:14. Whether
the hang still happens on the new build is not known yet.

After that restart Big Picture stayed in front. That was expected: the shell had stepped
aside for the menu before the hang, and only Home takes the screen back.

### The fourth capture, on the new build: the start, and hiding the popups (01:56 to 01:58)

**Setup.** The recorders now ran as transient user units (`systemd-run --user`), so they
outlive the ssh session. Steam was on build 1796257707, in GPU mode. The same cycle as
before (Steam button, B, Home). It hung on the second opening. The recordings are in
`~/steam-hang-tools/`: `focus-record-4.log`, `focus-spy-4.log`, `stacks-1203-015701/`.

**The two openings, from the focus record:**
- **01:56:55.551, normal.**
  - The shell released the screen.
  - gamescope set the focus to Big Picture.
  - *Then* Steam's browser set it to its menu popup and its full-screen popup in turn,
    gamescope once more to Big Picture, and Steam's browser three more times to the
    full-screen popup.
  - It settled there within 6 ms.
- 01:56:57.440: Home. gamescope gave the focus to the shell.
- **01:56:57.956, the hang.**
  - Steam's browser set the focus to its menu popup *before* gamescope had moved it off
    the shell.
  - gamescope set it back to the shell. That is its FocusOut correction: the focus had
    left its keyboard window for another top-level window.
  - The shell's release arrived, and gamescope moved the focus to Big Picture.
  - From then on Steam's browser alternated between its two popups, never settling.
  - gamescope set nothing more.

So in this one pair, the normal opening had gamescope move the focus to Big Picture
first. The hanging one had Steam's browser move it first, while the shell was still in
front, and gamescope bounce it back to the shell. One pair is not enough to call it the
cause.

**Hiding the popups from outside**, with `xdotool windowunmap`, during the hang:
- The menu popup `0x1600012`, at 01:57:38.1:
  - the fight stopped at once (3930 `SetInputFocus` a second before, 0 after);
  - the browser and GPU processes went idle;
  - the page process went on at about 125 % of a core, growing from 1.27 to 1.30 GB in
    10 s.
- The full-screen popup `0x1600006` too, at 01:58:07.1:
  - Steam's browser set the focus once to its holder `0x1600005`, then nothing;
  - the page process was still at about 125 %, at 1.37 GB.
- Its main thread was entirely in libcef, as in the earlier captures.

So the page's endless loop doesn't need the fight once it runs. Ending the fight doesn't
end the hang, and only a restart does.

The window logger only lists the root's children. The popups' holders are children of
Big Picture's window, so it never saw them.

### Recording during normal use (from 2026-12-03 02:01)

The focus recorder runs on, with the watchdog on, to collect more openings and hangs:
- the transient user unit `hang-focus-record`, appending to
  `~/steam-hang-tools/focus-record-long.log`;
- gone after a reboot; stopped with `systemctl --user stop hang-focus-record`.

To be read with the shell's journal ("Steam opened its menu", claims and releases) and the
watchdog's kills. The question: in every hang, does Steam's browser take the focus for its
menu before gamescope has moved it off the shell, and in every normal opening, after?

### Two hangs during use, and the race idea refuted (02:05 to 02:39)

The user cycled through the menu again (the Steam button, B, Home), with the focus
recorder and the watchdog on. There were 15 openings over the shell and two hangs, after
the openings at 02:06:16.717 and 02:38:44.669. The watchdog ended them (02:06:32 and
02:06:52, two processes; 02:38:59).

For each opening, the focus requests in the 0.3 s around "Steam opened its menu":
- **13 of 15, the two hangs among them**, went the same way:
  - Steam's browser set the focus to its menu popup three times first;
  - gamescope bounced it to the shell (its FocusOut correction), then to Big Picture
    as the shell's release arrived;
  - Steam's browser moved it to its full-screen popup.
  
  The normal ones then settled there within 25 ms, with one or two more requests at
  about +0.1 s.
- **2 of 15** (02:05:49.8, 02:38:37.5) had gamescope set Big Picture first. Neither
  hung.
- **In both hangs**, within 3 ms of gamescope's move to Big Picture, Steam's browser
  set the focus back to its menu popup, and from then on alternated between the two.
  In the 02:38:44 one, gamescope set Big Picture once more at +4 ms.

So the order that looked like the trigger at 01:56 is how nearly every opening over the
shell goes. Whether Steam or gamescope moves first doesn't decide it.

What the hangs had in common:
- they came at the end of fast runs of openings: 8 openings about 1.4 s apart before
  02:06:16, 4 before 02:38:44;
- the earlier hangs did too (01:20, 01:33, 01:56).

*Inferred:* a race inside Steam, between its menu closing and opening again, with the
popups' focus handling left inconsistent.

The same fast cycling made cecd drop the TV at 01:19 (the next entry).

### The same cycle without the shell: no hangs (02:45 to 02:50)

The user did the fast cycle with only Big Picture in front: the Steam button, B, over and
over, with no Home, so the shell never came to the front. It ran for about 4.5 minutes,
with the focus recorder and the watchdog on. **No hang.** The watchdog ended nothing.

The focus record had 157 bursts of focus requests, one per opening or closing.
- **gamescope set the focus in none of them.**
- Steam's browser alone moved the focus: to its menu popup, then to its full-screen
  popup, or back the other way. The new IDs were `…27` and `…25`.
- It settled within a few requests every time.

Over the shell, gamescope steps in on nearly every opening (13 of 15 earlier). The menu
opens while the shell is gamescope's focused app. Steam's popups take the focus, and the
popups sit inside Big Picture's window, which isn't the window gamescope wants focused.
So gamescope sets the focus back to the shell, then moves it to Big Picture once the
shell's release arrives.

So today, hangs came only when the menu opened while Big Picture was not in front, and
gamescope moved the focus under Steam's popups. That fits one earlier result: no hang with
the shell as a Steam game (11-28).

As the user put it: Steam opens its menu while its own interface is off the screen, and
Steam's popups have their focus taken away from outside while they open. The hang can
show up only at the next focus change, as on B at 01:51.

*Not explained:* the menus opened from inside Steam that hung on 11-22 (21:31) and 11-28
(12:58). At 12:58 the shell hadn't done anything for an hour. Either the shell isn't the
only way into the hang, or something else moved the focus then; it wasn't recorded.

### The Steam button, read alongside Steam (02:57 to 03:01)

The question was whether the shell could see the Steam button itself and step aside before
Steam's menu opens, so that the menu opens with Big Picture in front.

- **Only the Steam Controller opens Steam's menu.** The Nintendo controllers' Home goes to
  the shell and never reaches Steam.
- **Reading it.** Steam reads the controller through its hidraw devices: the 2026 Steam
  Controller's two USB dongles, `28de:1304` and `28de:1305`, nine interfaces. deck can read
  them (an ACL from Steam's udev rules), and hidraw gives every reader a copy of each report.
  While Steam runs, the kernel offers no gamepad device for it; `hid_steam` shows one only
  while no one has the hidraw device open. The puck's keyboard and mouse devices carry no
  Steam button.
- **The report layout**, from SDL's `SDL_hidapi_steam_triton.c` and `controller_structs.h`
  (packed): byte 0 is the report ID (0x42 state, 0x45 state over BLE, 0x47 state with a
  timestamp), byte 1 a sequence number, bytes 2–5 the buttons, little-endian. The Steam
  button is `0x00010000`. A report read from `hidraw5` matched.
- **A read-only probe**, `~/steam-hang-tools/steam-button-probe.py` (unit
  `hang-steam-button`), logged the button with timestamps next to the focus recorder. The
  user pressed it 11 times, 8 of them over the shell.
  - The button was held 122–200 ms.
  - **Steam acts on the release.** Steam's web helper set the focus to its menu popup
    24–71 ms after the release, 150–230 ms after the press.
  - The shell's "Steam opened its menu" came at the same moment as that focus change.
  - gamescope applies a base-layer change within 1–2 ms (seen at every claim and release
    today).
  - So stepping aside on the release, never mind the press, would leave tens of
    milliseconds before the menu takes the focus.
- **Three hangs in those 8 openings over the shell**: openings at 02:59:17.1, 02:59:41.0 and
  03:00:12.4, ended by the watchdog at 02:59:32, 03:00:02 and 03:00:32. That's a higher rate
  than earlier (2 in 15 at 02:05). Steam had not been restarted since 01:58 and had been
  had its interface killed by the watchdog six times since. Whether that matters is not known.

### Stepping aside at the Steam button: tried, still hangs (03:06 to 03:08)

The shell now reads the Steam Controller's hidraw devices itself (`session/SteamButton.*`,
read-only, on a thread of its own). It steps aside as the Steam button is let go after a
short press with no other button, instead of waiting for Steam's blur write.

Deployed at 03:06:49, after a fresh Steam start (03:06:24). The user did the fast cycle again
(Steam button, B, Home), with the focus recorder and the watchdog on.
- **It worked as built.** On all 18 presses, the shell released the screen within 1 ms of
  the button's release. Steam's blur write followed 50–75 ms later, and was ignored as
  already handled.
- **The 18th opening (03:07:57.25) hung anyway.** The watchdog ended it at 03:08:12. One in
  18, about the rate before.
- **gamescope no longer bounced the focus to the shell.** But it still set the focus to Big
  Picture several times around every opening:
  - at the release itself, as the focused app switched;
  - again 5–32 ms later;
  - again at the menu's opening (+50–71 ms), in between Steam's own requests.
  
  With Big Picture in front all along (02:45 to 02:50), gamescope set the focus in none of
  157 bursts.
- **Steam also reacted to becoming the focused app**: its full-screen popup took the focus
  1–8 ms after the release, before the menu opened.

So switching the focused app shortly before the menu opens still leaves gamescope and Steam
moving the focus while the menu's popups open. Why gamescope sets it at the menu's opening
is not known. One explanation would be that Steam maps or unmaps its popups differently
after the switch, and gamescope re-evaluates on every map. The recorder doesn't log
mapping yet, so this is untested.

### Stepping aside at the press: still hangs; given up (03:11 to 03:13)

The shell stepped aside the moment the Steam button was pressed instead, about 150 ms
earlier. Deployed at 03:11:44, after a fresh Steam start (03:11:17). The same fast cycle.
- 10 presses, every one handled as built.
- **The 9th opening hung** (press at 03:12:32.3); the watchdog ended it at 03:12:49.
- Around each press, gamescope set the focus to Big Picture at +0–6 ms and again at
  +4–31 ms, and Steam's full-screen popup took it at +1–20 ms. Then all was quiet until the
  menu opened, 135–196 ms after the press.
- **At the opening, gamescope set the focus to Big Picture again**, in between Steam's own
  requests. It did so in the hanging opening as in the others.

So no head start, of 60 ms or 150 ms, makes the opening look like one over a Big Picture
that has been in front all along: gamescope still steps in as the menu's popups open.
The user: likely a dead end for the shell. Until something else turns up, the menu hang
stays the watchdog's to end. A report for Valve with what was found here is drafted
(`steam-menu-hang-report.md`, not in the repository).

What differs at the menu's opening isn't known. Steam may show or hide its popups
differently after a recent switch of the focused app, so that gamescope re-evaluates the
focus. The recorder doesn't log mapping, so this is untested.

### Inside the stuck page: a style recalculation per focus change (2026-12-03, 03:20)

**Naming the stack without symbols.**
- Steam's `libcef.so` is Valve's build of CEF 126 (`126.0.0-6478v.3183+g659afd3+chromium-
  126.0.6478.183`, build ID `036c5781…`). It's dated 11-13, so it's the same library in all
  four captures.
- It exports only about 3000 symbols, and its debug file (`libcef.so.dbg`) isn't shipped.
- Its load address in the first capture's page process came from the stacks themselves.
  The right address puts every return address just after a call instruction:
  `0x7f372ae00000` fits 57 of 57, the next best 7.
- With that, each frame's function was found (Chromium keeps frame pointers:
  `push rbp; mov rbp,rsp` after padding). Its trace-event and histogram strings name it.
- Scripts: `findbase.py`, `frames.py` and `callees.py`, kept in `~/steam-hang-tools/` on
  gabecube. They run against a copy of `libcef.so` and a `stacks.txt` from `hang-stacks.py`.

The page's main thread, the same in every sample, from the bottom up:
- `RendererMain`, `RunLoop::Run`, `ThreadControllerImpl::DoWork` / `RunTask`: a task posted
  to the page, not JavaScript (no V8 frames).
- Five unnamed frames. One of them calls a function with the string "PseudoClass" (Blink's
  invalidation for pseudo-classes such as `:focus`). Another calls
  `Document::UpdateStyleAndLayout`.
- `Document::UpdateStyleAndLayoutTree` ("UpdateLayoutTree", `elementCount`),
  `Document::updateStyle`, `Document::recalcStyle` / `rebuildLayoutTree`.
- A recursion of two frames, more than 20 deep: the style recalculation walking down the
  element tree, then the matching for one element.

So the page spends its time recalculating the whole document's style, task after task.

*Inferred:* the tasks are the focus changes Steam's browser process passes on to the page,
one for each of its 4000 `SetInputFocus` a second. Each costs a full style recalculation.
The page can't keep up, so they queue:
- that would make the memory grow;
- the page would never get to idle work (garbage collection, DevTools: unanswered on
  11-28);
- it would keep working through the queue after the fight stops (01:57:38, about 40 s,
  maybe 150,000 changes, into the fight).

If that's right, the page isn't looping; it's behind.

To test it: hide the menu popup within a second or two of a fight starting, and see
whether the page recovers by itself within seconds.

### Breaking the fight early: the page recovers (03:20 to 03:35)

A test of the idea above: `~/steam-hang-tools/fight-breaker.py` (unit `hang-fight-breaker`,
log `fight-breaker.log`) watches every client's `SetInputFocus` through RECORD. When one
client sets the focus too often between two or more windows, it unmaps the narrowest of
them (Steam's menu popup) and logs the web helpers' CPU. Steam was restarted fresh at 03:20
for it, the watchdog stayed on, and the user did the fast cycle (Steam button, B, Home).

- **03:21, unmapping only** (threshold: 150 requests in 0.5 s).
  - One fight, caught 4 ms after the threshold; the page went from 93 % to normal within
    about a second, with no hang and no kill.
  - But after that the menu never showed again: blur, no menu.
  - Steam maps its popups once and leaves them mapped. Their holders are mapped and
    unmapped as the menu opens and closes. So a popup unmapped from outside stays unmapped.
  - Mapped back by hand (03:24:40), the menu rendered again.
- **03:26, unmap, then map back 0.5 s later.** 46 openings, 5 fights, each broken. No hang,
  no kill. The user noticed a slight delay before the menu on some openings.
- **03:29, map back after 0.1 s.** 23 openings, 4 fights broken. No fight started again in
  the 0.5 s after the map-back (0 requests each time). The delay seemed the same, so it
  isn't the map-back; more likely the page catching up on what queued before the break.
- **Thresholds, from the recorded data:** normal openings never had more than 12 requests
  in any 100 ms (74 openings); fights had 45–115 in their first 20 ms. The threshold went to
  30 in 100 ms.
- **03:31, a proper hang, the breaker's own fault.**
  - A fight at 03:32:05.3 was caught 15 ms in.
  - The next opening's fight (03:32:06.8) fell into the breaker's 2 s pause after a break
    and ran unchecked for about 0.5 s (about 2000 changes) before it was broken at
    03:32:07.3.
  - The fight stopped, but the page stayed at 100 % until the watchdog killed it at
    03:32:22.
  - So half a second of fight left the page more than 15 s behind: the pile-up is that
    costly.
  - The pause went down to 0.15 s, just past the map-back.
- **03:33 to 03:34:** 58 openings, no fight at all, so the shorter pause wasn't tested.
  That's unlikely at the earlier rate of about 1 in 9. That run came after the watchdog's
  kill had made Steam rebuild its interface (03:32:22), and whether that matters is not
  known.

So breaking the fight within milliseconds, and mapping the popup back, ends what used to
be a 15 s hang and a kill in about a second, with the menu working afterwards. This
strongly supports the reading that the page isn't looping but behind. Whether the menu then
always shows correctly, and how it behaves over days, is still to be seen.

Left running from 03:35, with the watchdog on, until the next reboot (a transient unit). The
focus recorder and the Steam button probe were stopped at 03:14, with their logs kept and
compressed.

### The breaker over a day, and a repro with its final settings (2026-12-03, 03:35 to 18:35)

Settings since 03:32:48: a fight is more than 30 `SetInputFocus` from one client in 0.1 s;
the menu popup is mapped back 0.1 s after the unmap; the breaker pauses 0.15 s after a
break.

- **03:35 to 18:30, normal use:** 39 menu openings, one fight (03:36:00), broken. The
  watchdog killed nothing. gabecube didn't reboot, so the transient unit kept running.
- **18:30 to 18:35, the fast cycle again** (Steam button, B, Home): 130 openings, 9 fights.
  - Each fight was detected at 31 requests and unmapped 3–5 ms later.
  - The popup was mapped back 0.1 s after that, and the following 0.5 s had 0–1 requests.
    No fight started again.
  - The watchdog killed nothing.
  - Steam's web helpers reached 90 % of a core in 2 one-second samples in the 20 s after the
    breaks.
  - The user: no obvious hang.

The breaker turns the menu hang into a short stutter. So far it has handled 22 fights in
about 380 openings, with one hang: the one let through by its earlier 2 s pause.

### In the watchdog (2026-12-03, 18:37)

Decided with the user: the breaker belongs in `system/steam-ui-watchdog`, as its first layer,
with the 15 s kill as the backstop. It records through RECORD on a thread of its own and
reads the windows' widths with `XGetGeometry`. Its settings are as above: 30 changes in
0.1 s, the popup hidden for 0.1 s. The user services have no `DISPLAY`, so it defaults to
`:0`.

Installed at 18:37:25, replacing the temporary breaker. In the user's fast cycle:
- 103 menu openings, 7 fights broken.
- No kill, and the user saw nothing wrong.
- The watchdog's process: about 18 MB, 0.5 % of a core.

## The TV stayed off: cecd had dropped its device (2026-12-03)

At 02:32:20 a key woke the screen from off, and the TV stayed in standby. The shell's
`TvPower` waited the full 10 s for the link, then woke anyway: cecd answered
"Unknown object '/com/steampowered/CecDaemon1/Devices/Cec0'", and after 45 s it gave up.
Its standby at 02:16:21 had failed the same way (the TV went off by itself later, without a
signal), and so had every volume change of `cec-audio-control` since 01:29.

- cecd had dropped its one device at 01:19:42 ("Deregistering path …/Cec0") and never took
  it back; `/dev/cec0` was there all along and the HDMI output read connected. The first
  time in its log since 11-30.
- Just before: Steam's menu opened and closed many times from 01:19:14 (the Steam button
  and Home pressed fast in turns), and cecd logged "TV did not respond to wake
  immediately" 12 times, every 2.3 s, from 01:19:17 until the drop. Steam sends a CEC Wake
  on every opening of its menu (seen 11-28, "Steam unstable"); the TV was on, and cecd
  takes no answer to a wake as a failure. *Inferred:* the wakes piling up made cecd give up
  on the device. Its condition for dropping a device is not known.
- The kernel's `enabling link 1 failed: 19` at 02:32:20 is gamescope enabling the output
  while the TV was in standby, not part of the cause.
- `systemctl --user restart cecd.service` (02:35:07) brought the device back at once; a Wake
  then brought the TV on, and it answered `90 00` (on).

## cecd's dropped device: the cause, a rescue and a fix (2026-12-03, 18:40 to 19:10)

Follows "The TV stayed off: cecd had dropped its device". The user: this belongs with the menu hang. Same trigger.

- **It happened again**, at 02:46:10, after the manual restart at 02:35:07: 15 "TV did not
  respond to wake immediately", 2.3 s apart, during the fast menu cycling with Big Picture
  alone (02:45 to 02:50), then "Deregistering path …/Cec0". From then on the shell's `Wake`
  and `Standby` and `cec-audio-control`'s volume failed with "Unknown object", until 18:55.
- **The cause, from cecd's source.** cecd is `linux-cec` (Valve's, Rust:
  https://gitlab.steamos.cloud/holo/linux-cec; gabecube runs the package `cecd 0.3.0-3`;
  `main` is at 0.4.0, 2026-11-20).
  - System messages, Steam's wakes among them, reach each device task through a tokio
    `broadcast` channel of capacity 10 (`system.rs`, `channel(10)`).
  - A wake keeps the device task busy for about 2.3 s: `WAKE_TRIES` 2 × `WAKE_DELAY` 1 s,
    plus the active-source attempts. Those are the log lines 2.3 s apart.
  - Steam's menu asks for a wake every time it opens. Opened faster than that, more than
    ten queue up, and the receiver gets `RecvError::Lagged`.
  - The device loop takes any error for the end of the channel (`device.rs`: `let Ok(message)
    = message else { break; }`), leaves the loop and deregisters the device. Nothing ever
    registers it again.
  - The configuration task (`system.rs`) has the same pattern: on a lag it returns an error
    and stops handling `ReloadConfig`.
  - Still so on `main`. No issue or merge request about it in that project; #6 (remote keys
    ignored for 2 s after every wake) is about the same wake.
- **The rescue, in the watchdog** (`system/steam-ui-watchdog`, its third part).
  - Every 10 s it compares the `/dev/cecN` nodes with cecd's objects on the session bus
    (`busctl --user --list tree com.steampowered.CecDaemon1`).
  - A node missing its `…/Devices/CecN` on two looks in a row gets cecd restarted, at most
    once a minute. Nothing is done while cecd isn't on the bus at all.
  - Installed at 18:54:57. It found the device dropped since 02:46 and restarted cecd
    within 20 s. cecd found `/dev/cec0`, registered `Cec0`, and the device became active.
- **The fix, for upstream:** a lag is logged and skipped; only a closed channel ends either
  loop.
  - A test, `test_system_message_lag`, holds the device busy while 20 messages are
    broadcast, then checks the device is still on the bus and takes requests. Without the
    fix it fails with the same `UnknownObject`; with it, all 105 cecd tests pass, and
    `cargo fmt --check` is clean.
  - Patch and a merge request text: `cecd-broadcast-lag.patch` and
    `cecd-broadcast-lag-mr.md`, not in the repository and not posted.

### How the fix gets to Valve (2026-12-04)

- `holo/linux-cec` on Valve's GitLab (https://gitlab.steamos.cloud/holo/linux-cec) takes
  registrations, but a new account can't fork, so it can't open a merge request. Its three
  merge requests are all from Valve's own branches, and the project has no forks.
- Outside fixes come as a patch attached to an issue: #4 (a wake missed after resume) and
  #7 (logical address flags) did, and Valve committed both with the issue's author as the
  commit's author (775266b, f9b3351).
- OpenGamingCollective's GitHub `linux-cec` is a mirror of Valve's stuck at cecd 0.3.0 since
  July, wholly contained in Valve's `main`. Its PR for the resume wake was closed unmerged on
  the day the same change landed in Valve's `main` through issue #4.
- So the fix became a `git format-patch` commit against Valve's `main`, attached to an issue.
  The user posted it as #8 (https://gitlab.steamos.cloud/holo/linux-cec/-/issues/8).
- The other open issues are near it. #6 is the 2 s wake itself: the device task sleeps
  through the wake's retries, so the remote's keys stall for about 2 s every time Steam's
  menu opens, and its attached patch keeps the retries as a deadline in the run loop
  instead. With that, wakes would no longer pile up, so it should also keep #8 from
  happening in practice. #5 reconfigures a DP-to-HDMI adapter's CEC device after resume.
  Their patches need a sign-in to download; whether #6's applies together with #8's is
  untested.
- Decided with the user: no cecd of our own for now; we wait for Valve. Remote input over CEC
  is off here (`uinput = false`), so #6's stall doesn't reach us, and the watchdog brings a
  dropped device back within about 20 s. The drop took fast menu cycling, which only the
  hang tests did. A patched cecd under `/home`, started through a drop-in for the user
  service, was weighed and set aside: it would have to keep up with what SteamOS Manager
  expects across SteamOS updates, for little gain.

## Steam's menu hang: a repro script for Valve (2026-12-04)

For the bug report, posted by the user as https://github.com/ValveSoftware/SteamOS/issues/3166
with the script attached (neither is in the repository): `steam-menu-focus-poc.py`, one
Python file on libX11 alone, plays only the shell's part. A plain X11 window with its own
`STEAM_GAME` ID puts that ID first in the base layer, removes it when Steam writes
`GAMESCOPE_BLUR_MODE`, and puts it back 1.5 s later. Steam sends no X signal when its menu
closes, so the return is on a timer.

- Run on gabecube at 16:43 with the shell and the watchdog stopped, the user cycling the
  Steam button and B: the menu hung at the 9th opening, 74 s in.
- The focus record shows the same start as with the shell: the web helper focuses the menu
  popup (0x160001f), gamescope sets the focus back to the script's window, then to Big
  Picture. Then the web helper alternates between the menu popup and the full-screen popup
  (0x160001d), 3300 to 4200 `SetInputFocus` a second, still going 26 s later.
- The watchdog, started again at 16:45 with the fight still running, broke it on its first
  look ("31 changes in 0.1 s"). No page process had to be ended in the next 40 s, and the
  user found Steam's interface working afterwards.

## Known bugs move to GitHub issues (2026-12-04)

Decided with the user: our bugs are issues on https://github.com/Dethware/GabeTV/issues
(label `bug`), linked to where they are reported upstream (label `upstream`). The docs link
to them in place of describing the bugs. The first seven: #1 Steam's menu hang
(ValveSoftware/SteamOS#3166), #2 cecd's dropped device (holo/linux-cec #8, #6), #3 Settings
rows changing values on the way through, #4 the remote not waking the machine after the
power button or Steam's power menu, #5 the web app's "double free or corruption" on exit,
#6 a music video left in its first two seconds pausing, #7 the visualizer's sound capture
not reconnecting.

## Settings without losing the place in an album (2026-12-06)

Reported by the user: going through an album, the screensaver came too soon; going out to
Settings to change it lost the place in the album. The album and viewer stayed loaded all
along, but Settings always closed to the Home page, opening the album again started at its
first photo, and the remote had no way to Settings except the top bar.

Decided with the user:

- The power dialog becomes the Menu, with Settings as its first item, over anything on
  screen, as Steam's menu is over a game. Dismissing it, or closing Settings opened from
  it, goes back to what was on screen (an app, a game, Steam); this also changes the old
  dialog's Cancel over a game, which used to leave the shell in front of the frozen game.
- Settings opened in the shell closes to the page it came from.
- Albums and memories go back to the photo last seen, kept for a time chosen in Settings
  (not, an hour, a day, a week, a month, always); a week at first.

Tried on the TV: the first version found the photo and lost it again, since every month of
the album that arrived replaced the grid's model and put the selection back on the first
photo. Kept by its ID, it went back to the photo, but the thumbnails at the album's start
loaded first. Measured from gabecube: the biggest album, 4436 photos in 50 months, lists
in 0.04 s and its months at about 25 ms each (1.3 s in all), so the list isn't slow; each
replaced model rebuilt the tiles at the top and requested their thumbnails ahead of the
ones on screen. With the grid's own list growing instead, and empty until the remembered
photo has arrived, the user: better; some caching could help more.

## Music (2026-12-06)

What the user wants from music, the library on mikoshi, a survey of servers, clients and
protocols, and a proposal, discussed with the user. Music turned out wider than the TV
(the phones, the workstation, a hub on mikoshi), so it is a project of its own: `music`, a
private repository beside GabeTV in `~/projects/homenet`, whose log holds all of it. What
the TV gets from it: a player program and a Music place in the shell (`DEVELOPMENT.md`,
Apps).

## The remote reconnected as the machine went to sleep (2026-12-07)

Coming home in the evening, the remote couldn't wake the machine; only the machine's own
power button did (19:39:53). From the shell's journal:

- 15:21:15 the remote let go by itself; the shell suspended ("asked for").
- 19:27:43.479 a resume; the shell waits to see whether the remote woke it.
- 19:27:43.510 the remote connected: the ready state.
- 19:27:43.614 bluez reported the remote disconnected ("remote let go"); the shell asked
  logind to suspend at once.
- 19:27:43.709 the remote connected again, 95 ms later, before the machine was asleep.
  wake-log: "going to sleep; Bluetooth connected: Chromecast Remote".
- Nothing woke the machine until the power button. A remote connected at sleep can't wake
  it ("Waking the machine with the remote", 2026-11-22).

The drop was not the remote letting go: it came back within a tenth of a second. Fix: a drop
counts as letting go only once the remote has stayed away for 2 s (`IdleController`,
`LetGoGraceMs`); `sleepIfDue()` waits while that runs.

The same day the remote woke the machine by itself six times while nobody was home (11:22,
11:59, 13:18, 13:48, 14:19, 14:51), each followed by the ready state until the remote let
go 30 minutes later: about three hours awake with the screen off. The user is looking for a
remote that wakes only on a key press, or whose movement wake can be told apart and used.

## Place names for Uganda (2026-12-08)

The albums the TV account sees: 7754 assets, 228 of them in Uganda. Immich's labels there:
Soroti ×81, Kampala ×61, Bweyogerere ×35, Kireka ×16, Entebbe ×8, and nine more towns.

- GeoNames `UG.zip`: 11 455 populated places (10 961 `PPL`, 40 `PPLX`). Admin levels:
  `admin1` the four regions, `admin2` the 122 districts ("Wakiso District"), `admin3`
  counties, then sub-counties and parishes. None of them is a town: Wakiso District
  surrounds Kampala and holds Entebbe, Kireka and Bweyogerere.
- Nearest GeoNames place for each photo: median 0.8 km, at most 2.5 km away.
- Two rules for the town were tried on the photos and shown to the user:
  - the district: "Buyira, Wakiso" where Immich says Entebbe, "Mukireku, Wakiso" for
    Bweyogerere;
  - the nearest town by Immich's rule (500+ people or a seat, no `PPLX`; 212 such places):
    "Buyira, Entebbe", "Mukireku, Bweyogerere", "Ojingai, Soroti". On its own it names
    Kampala's centre after a division ("Nakasero, Kampala Central Division") and Nakawa
    after Kireka, so everything in Kampala District (`admin2` 37) counts as Kampala.
  - **Chosen by the user: the nearest town.**
- Result: Nakasero, Kampala ×42; Ojingai, Soroti ×27; Bukasa, Kampala ×25; Ongoratok,
  Soroti ×15; Mukireku, Bweyogerere ×10; Gama, Soroti ×9; Buyira, Entebbe ×6… The Soroti
  photos split into about ten villages. Sweden's and Czechia's lines in the list are
  unchanged.
- Doubtful: the 25 "Bukasa, Kampala" photos are ones Immich calls Bweyogerere. That Bukasa
  (0.31667, 32.66667, coordinates rounded to a minute) is coded as Kampala District, close
  to its eastern edge; it may be in Wakiso.

## Photos at one spot share a name (2026-12-08)

The user saw photos taken metres apart in "Uganda 2026" with different names. Photos taken
in a row (by time) compared, nearest place for each:

- **The phone's position jumped.** Three times two photos 6 s apart are kilometres apart in
  their files: 30 Nov 16:13 (6.5 km, Osuguru → Kasilo), 5 Dec 13:20 (0.9 km, Kireka →
  Banda), 5 Dec 16:17 (8.9 km, Kampala → Mawanga), East Africa time. The shell can't tell
  which is right; the user corrects them in Immich, together with the 23 photos that have
  no location at all (on the travel days, and six taken within a minute of located ones).
  The other name changes that day follow a drive from Kampala to Entebbe at car speed.
- **A spot between two places.** 28 Nov, 13:30 to 15:26: 10 photos within 16 m, each
  about 1.35 km from both Odera and Opiyai (the two distances within 13 m of each other);
  the names split 5 / 5. The only such spot among the album's 47 spots (300 m groups).
- Fix in the shell (`SpotNames` in `ImmichClient.cpp`): a photo within 100 m of the previous
  photo with coordinates takes its name. First tried with "and within 10 minutes", which
  renamed nothing: that visit's photos have gaps of 21 and 77 minutes.
- Replayed over every album the TV account sees: 42 of 4179 located photos renamed, all at
  spots between two neighbouring districts or villages (Djurgården / Ladugårdsgärdet ×11,
  Řečkovice / Medlánky ×10, Övra Runby / Upplands Väsby ×6, Odera / Opiyai ×5, Staré
  Město / Josefov ×3…).

## The music player, its own app (2026-12-08)

Decided with the user for the music project's first stage, which aims at something that
works before anything moves between devices:

- **The player is built here, in GabeTV** (`apps/music`), not as a core in the music
  project's private repository that GabeTV fetches at a pinned commit: nothing to set up
  between the repositories before something plays. Its core (Navidrome's API, the player)
  moves to the music project once a second device needs it.
- **An app with its own screens, shown by the shell like the visualizer**, not a player
  service with a Music place in the shell as first planned. One program instead of two and
  a D-Bus interface between them to design; the shell needs only a tile, to let it play on
  when it is left, and the top bar. A Music place in the shell can still come later.
- **The TV signs in to Navidrome as its own user**, `tv`, which Navidrome already has. Each
  person's view of the library waits for user profiles, which come before the further
  music features.
- On mikoshi first (in the `machines` repository): Navidrome backed up nightly, pinned to
  0.65.0, with a lyrics plugin that fetches from LRCLIB. The player gets lyrics through
  Navidrome's OpenSubsonic `getLyricsBySongId`.

The scaffold (`apps/music`: the files as the finished app will have them, interfaces
declared, nothing playing yet) builds in a toolchain image with SteamOS's mpv added, as
Jellyfin's; with libmpv and the libraries SteamOS lacks, the folder is 18 MB.

## The music player works (2026-12-08)

The first version of `apps/music`, and the music player in the shell (a Home tile,
`audioOnly`, the top bar, closing after half an hour paused, asking before a Steam game).
Not on the TV yet.

Tried on the development machine: a Navidrome 0.65.0 of its own in Docker on localhost,
with seven generated tracks (sine tones as mp3, flac and ogg; two albums with covers, a
jwz-style mixtape tagged as a compilation, a `.lrc` beside one track), and the program in
the build image with Xvfb and xdotool for keys, screenshots taken from the X server, and
`busctl` for MPRIS on a session bus of its own (`MUSIC_AUDIO_OUTPUT=null`, no sound server
there). Seen working: the library and its tabs, an album, Play, Now playing with the synced
line moving, the queue, next and pause from keys and from MPRIS, plays reported (Navidrome
logged "Scrobbled" and the album's play count went to 1), the queue saved to Navidrome and
restored paused at its position on the next start, an artist's page. The shell built with
the Music tile and was looked at the same way, its window sized by hand (no gamescope).

- **What Navidrome answers.** `getAlbumList2` gives OpenSubsonic's `isCompilation`, so
  Albums and Compilations split by it. `playCount` is left out of an album nobody has played
  (0 here). A compilation with no picture has no `coverArt`. `getPlayQueue` with nothing
  saved answers ok with an empty `playQueue`. `getLyricsBySongId` gave the `.lrc` as synced
  lines in milliseconds. Navidrome found a picture for the test artist on its own (its
  metadata agents).
- **A crash on quitting.** Saving the queue from `aboutToQuit` crashed inside
  `QCryptographicHash::hash` (the MD5 of the sign-in), every time, also with nothing played;
  SteamOS's Qt hashes through libcrypto. Not looked into further: the queue is now saved two
  seconds after each change, on pause and every half minute while playing, and nothing is
  sent on quit, which also covers the service being stopped.
- **The first key in the queue was lost.** Now playing's queue follows the current track
  through a `Binding` while it doesn't have the keys. When it got them, the binding put back
  its old value after the first Right had moved the selection; `restoreMode:
  Binding.RestoreNone` keeps whatever it is.

## The music player on the TV (2026-12-09)

Deployed the night before. On the TV it plays from Navidrome on mikoshi, and lyrics show
(from the files beside the tracks and from Navidrome's lyrics plugin). The user: it works,
and the interface needs a lot of work.

## The music player's screens, second round (2026-12-09)

After the first evening with it on the TV, the user: no seeking is a big one; it wasn't
obvious where Now playing was or how to get back to it; the queue was odd (Now playing's
keys went to something invisible that changed tracks, or to the queue strip); there was no
way to put things into the queue or take them out; choices such as the sort order should be
kept. References they gave: YouTube Music's player page (cover, and Up next and Lyrics as
tabs beside it), its album page, Google Play Music's player bar along the bottom (liked,
but made for a mouse: below a long list a remote can't get to it easily), and Spotify's
article on TV spatial navigation (only actionable things take focus; focus stops at an
edge, menus may wrap around; a dialog blocks what is behind it; nothing in it about player
controls).

Decided with the user:

- A player bar along the bottom of every page, holding the controls; Now playing has none of
  its own. Back from inside the library goes up to its tabs, Up from the top wraps around to
  the bar, Down past the last row lands on it. To be tried on the TV.
- Holding OK opens a menu for queue actions, as on the shell's tiles. A "…" button for the
  same is the alternative if holding doesn't work out.
- Home rows: recently played, recently added, most played. Playlists later (there are
  few, and some live on YouTube and Spotify).
- Shuffle and repeat in the bar: later.
- Search: not now, maybe a later extension. Big platforms need it because they have all the
  music; a library this size should be structured well enough to make it mostly unneeded.
- Choices made in the player are kept between runs.

Before the screens, a pass over the code (the player's `DEVELOPMENT.md` has the result):
covers were downloaded again every time a tile was made, because each URL was signed with
a new salt and so never hit Qt Quick's cache; lists were plain JavaScript arrays rebuilt on
every change; every page heard every answer from Navidrome; one error message served the
whole program; the library never loaded again after a failure.

## The music player on the 4K screen (2026-12-09)

On the TV the user found the tiles very small on the 55" 4K screen: "scaling is a must".
The player had no scaling: its sizes, written for 1080 pixels, were drawn at half that size
on 2160. Also asked for: the progress line not to change its layout with the keys on it
(keep the times visible); previous, play and next centred on one line (they were aligned at
their tops: play is bigger); a button for the lyrics in the bar; and lines of synced lyrics
to go to, by choosing one and pressing OK.

- The scaling of the shell and the web app (Qt's scale factor from the X screen's height,
  set before the application exists) is now in `../shared` as `scaleToScreen`, which the
  player uses with 1080: 2.0 on the TV. The shell and the web app keep their own copies for
  now (1440: 1.5). The player is therefore a third larger than the shell, on purpose for
  now; the user will see whether it fits.
- Tiles grew besides: five columns instead of six, Home's at 350 instead of 280.
- Tried with the test Navidrome at 3840x2160 (the test script can now run at any size):
  "UI scale 2.00", the bar's buttons centred, the times at both ends of the line, the
  lyrics button opening Lyrics, choosing "Fourth line" and OK went to 0:12.
- Found on the way: on the Lyrics tab nothing on Now playing had the keys, so Down went
  straight into the bar. The tabs now have them by default; the queue takes them on Up next.

## Choosing a line of the lyrics (2026-12-09)

The user liked going to a line of the lyrics ("I don't think I've seen that feature
before"), and asked for: playing from the chosen line when paused (the remote has no play
key; with one, they'd have it the other way); the sung line jumped around for a few frames
after choosing one, sometimes leaving the line before it marked; and going through the
lyrics by hand also without times, at this size.

- OK on a synced line now also plays. A line counts as sung 0.2 s before its time: a seek to
  its start can land a few milliseconds short of it. With four screenshots right after OK
  the chosen line stayed marked in all of them.
- Plain lyrics take the keys too; OK does nothing there.
- Found on the way, while trying a track by its row: a list that a page filled after
  opening (an album's tracks) had no current row, so the first key in it only made the
  first row current. `ItemModel` now fills an empty list as an insertion, not a reset.
- The test library got plain lyrics (`.txt`) for its second track.

## Round from the bar to the top (2026-12-09)

The user asked for the other half of reaching the bar from the top: Down from the bar's
buttons now goes round to the top of the page (the library's tabs, Now playing's tabs, an
album's artist link). Found while trying it: Up from the library's grid went to the last
tab rather than the current one. Qt's `KeyNavigation` sets the reverse link on its target
by itself, so every tab's `KeyNavigation.down: grid` made the grid's Up point at whichever tab
set it last; the grid and Home now name their Up (the current tab). Coming into the tabs
lands on the current tab everywhere, as in the shell.

## A black screen after a wake: the TV; the watchdog's breaker was off (2026-12-10)

The user woke the TV with the remote at 19:02; the screen stayed black for 23 minutes. From
the journals and Steam's logs:

- 19:02:07 resume (the remote); 19:02:08 Home; 19:02:22 the TV on (12.75 s, one wake).
  The HDMI link came back at 19:02:17 at 3840x2160@120 (60 Hz before), HDR on and off again.
- The user pressed the Steam button while the screen was still dark: it turned the Steam
  Controller on (a virtual gamepad at 19:02:22), then `onGlobalMenuButtonDown` in Steam's
  interface log at 19:02:23, :32 and :34 opened and closed Steam's main menu (`MainMenu …
  WasHidden 0/1/0` in `webhelper.txt`). The shell took that as "Steam opened its menu" and
  gave the base layer back (`413091, 769`); Home took it back each time.
- Black throughout, with the shell or Steam on top. Everything on gabecube reported normal:
  the TV answered `pwr-state: on` over CEC, `HDMI-A-1` connected with DPMS on, the shell
  had the base layer and focus. None of these helped: CEC Image View On and Active Source
  (3.0.0.0), Active Source 1.0.0.0 and back, `drm_sleep_external_screen` 1 then 0,
  `composite_force` with `debug_force_repaint`, restarting Gaming Mode (19:20:38; gamescope
  set 3840x2160@120 again without errors).
- The user: the OLED was on, just showing black (its pointer from the LG remote moved over
  it). Home on the LG remote took it off gabecube's input and back (cecd: the device
  "became inactive" 19:25:02, "active" 19:25:13), and the picture was there. **A TV
  glitch**: on and on HDMI 3, the TV showed nothing of the signal until it switched inputs
  itself; switching by CEC didn't do it.

- Found on the way: `steam-ui-watchdog` had logged at its start with the boot of 2026-12-04
  17:16:27 "focus fights: can't open X display :0; only ending hangs", and never tried
  again. Started by hand earlier (2026-12-03, 2026-12-04 16:45) it opened `:0` at once, so
  at boot the service starts before gamescope's X server. For six days only the second
  layer (ending a hang after 15 s) was working.
- Fix: the breaker tries the display again every 5 s, saying once that it waits, and starts
  over when the X recording ends. Tried on gabecube without touching the running service:
  display `:9` (none) waited; `:0` recorded at once.

## A second remote: Google TV Remote (18D1:9451) (2026-12-10)

A replacement bought to see whether another remote wakes the machine by itself as the
Chromecast one does ("The remote reconnected as the machine went to sleep", 2026-12-07).
Paired next to the old one; both stay paired and connected.

- Shows up as "Google TV Remote" (`bluetooth:v18D1p9451d0105`), one evdev device "Google TV
  Remote Keyboard". Same Android TV Voice service (`ab5e0001-…`) as the old remote, plus
  `fff0` and no Scan Parameters service. logind watches it for system buttons.
- Only the ring, Back, Home, Mute and volume worked: the key map matched `p9450` only.
- Raw codes (`evtest`, as a `systemd-run --user` unit; one started with `nohup` over SSH
  died with the connection):

  | Button | HID usage | evdev key (code) | Old remote |
  |---|---|---|---|
  | OK | `c0041` | `KEY_SELECT` (353) | same |
  | Back / Home | `c0224` / `c0223` | `KEY_BACK` / `KEY_HOMEPAGE` | same keys |
  | Assistant | `c0221` | `KEY_SEARCH` (217) | voice service only |
  | YouTube / Netflix | `c0077` / `c0078` | 588 / 589 | same |
  | Input | `c0186` | `KEY_SPREADSHEET` (423) | `c0089`, `KEY_TV` |
  | Mute | `c00e2` | `KEY_MUTE` | same |
  | Volume up / down | `70080` / `70081` (keyboard page) | `KEY_VOLUMEUP` / `DOWN` | IR to the TV |
  | Power | `c0030` | `KEY_POWER` (116) | `c019e`, `KEY_SCREENLOCK` |
  | Ring | `c0042`–`c0045` | arrows | same |

- `HandlePowerKey=ignore` in logind, so its Power did nothing harmful.
- Key map: a second block for `p9451` in `90-chromecast-remote.hwdb` (OK → `enter`, YouTube
  → `prog1`, Netflix → `prog2`, Input → `prog3`, Power → `sleep`, so it is the old
  remote's Power).
- Unpairing the old remote: the shell switched to the new one by itself ("the remote was
  removed", then "the remote is \"Google TV Remote\"", its voice service two seconds later).
- The map was in the kernel at once (`evtest` listed `KEY_ENTER`, `KEY_PROG1`… as supported),
  but OK, YouTube, Netflix and Power still did nothing: gamescope had the device open from
  before, and its input library drops codes the device didn't offer when it was opened.
  Disconnecting the remote (`bluetoothctl disconnect`) made it come back as a new device,
  and then they worked.
- Volume and Mute came to the machine over Bluetooth (Mute "blinks the focus in the shell",
  volume "does something, but not well"). The old remote sends them to the TV as infrared.
  The new remote has the same programming service (`d343bfc…`): `remote-ir.py lg` (now
  finding either remote by name) loaded the three codes, same lengths as on the old one.
- **Does moving it wake the machine?** (the reason for the new remote)
  - `bluetoothctl block` plus `scan on` (with `duplicate-data on`), 20:17–20:22: the remote
    never showed up, not even for a Home press. bluez hides a blocked device's
    advertisements; the old remote's were seen with `btmon` (root).
  - Unblocked and disconnected from gabecube (`bluetoothctl disconnect`, 20:22:27), left
    still, then moved for half a minute at 20:25 without a press: it stayed disconnected.
    It reconnected at 20:26:57, likely on the user's next press. The old remote reconnected
    on movement alone. *Inferred:* this one doesn't, but it was disconnected by gabecube,
    not let go by itself after 30 minutes; the wake log over the next days decides.
  - After that reconnect no key arrived, also not at `evtest`, although the HID device was
    back. A second disconnect and a press to reconnect (20:29:55) brought the keys back.
    *Inferred:* a side effect of the block and unblock. `bluetoothctl connect` from
    gabecube fails: the remote only connects when pressed.
- **Connected at sleep, it wakes the machine** (the old remote can't; issue #4). Sleep from
  Steam's power menu at 20:45:00, wake-log: "Bluetooth connected: Google TV Remote". One
  press of Home about 30 s later woke it at 20:45:38: IRQ 9, the Bluetooth adapter's USB
  wake counter (`1-5`) moved, bluez "Controller resume with wake event 0x0". The shell
  took it as "the remote held on at sleep, so something else woke us" and woke fully (TV
  on 7.7 s later). The connection had dropped during sleep ("remote let go" at resume);
  the remote reconnected 10.5 s after the resume, and keys worked from then on (Home
  20:45:51). The user: "it took a bit for it to start responding afterwards".
  So with this remote, sleeping with it connected is fine; waiting for it to let go is
  needed only for the old one.
- **Flat batteries** (the ones it came with): connected from 20:45, voice used a few times
  around 22:11, then "remote gone" at 22:14:46 and silence. Nothing in the system journal,
  no advertisements in a 20 s scan. Fresh batteries brought it back. The remote has the
  standard Battery Service: bluez shows "Battery Percentage" and UPower lists it
  (`bluetooth_generic_dev_C4_19_D1_00_8C_8F`), 100 % with the new batteries. Readable only
  while connected; how it reports as the batteries run down is not known yet.
- Open: `RemoteLink` follows the first paired device with the voice service, so with two
  remotes paired the sleep logic waits for only one of them, and the Assistant listens to
  only one.

## The Google TV Remote's first night and day (2026-12-11)

The old remote is gone (to the Chromecast); only the Google TV Remote is paired.

- **No wake from movement.** Two sleeps, both asked for over D-Bus (`dbus-send` in the user
  session), both with the remote connected ("going to sleep; Bluetooth connected"):
  - 00:41:19, woken 10 s later (IRQ 9, Bluetooth's `1-5` counter).
  - 00:41:40, asleep until 08:47:00: 8 h 5 min, woken the same way. The remote was back at
    08:47:14 and Home arrived at 08:47:15.
  - *Inferred:* both were presses, not movement. Not confirmed with the user yet.
- **The shell's own sleep never happens with this remote.** The shell waits for the remote
  to let go of its connection before sleeping (for the old remote, "The remote reconnected
  as the machine went to sleep", 2026-12-07). The new remote never lets go: it stayed
  connected for hours, so the machine sat awake with the screen off:
  - 10:06 ("sleep is due; waiting for the remote to let go") until 11:03;
  - 12:03 until 16:28;
  - 17:03 until 18:06.

  Asking for sleep with Power at 00:37–00:38 turned the screen off six times, and each next
  press called it off again ("sleep called off"); the machine slept only from the D-Bus
  request at 00:41.
- The night before, the remote went from 20:45 to 22:14 connected without a drop (then flat
  batteries).
- The user: the wakes were most likely presses; the remote doesn't seem to have a motion
  sensor.
- **Decision:** the workarounds for letting go (the wait before sleep, the 2 s grace, the
  ready state) now apply only to the Chromecast remote, told apart by bluez's `Modalias`
  (`bluetooth:v18D1p9450…` against `…p9451…`). With the Google TV Remote the machine sleeps
  as soon as sleep is due, and every wake turns the screen on.

## The Google TV Remote's connection drops the Joy-Cons (2026-12-11, evening)

Ring Fit Adventure, the first Joy-Con session with the Google TV Remote paired. The user:
the right Joy-Con "stopped responding to motion"; the ring on screen was "slowly turning
on screen, but not controllable". Then a Joy-Con dropped again.

- **With the remote connected** (LE, the whole time): five drops between 20:35 and 20:51,
  all with "disconnect reason: Unknown", the last report about 200 ms before and many reports
  lost on the radio before each drop:

  | Time | Joy-Con | Reports lost |
  |---|---|---|
  | 20:35:57 | R | 84 |
  | 20:39:15 | L | 92 |
  | 20:40:37 | L | 11 |
  | 20:48:54 | R | 139 |
  | 20:51:04 | L | 126 |

  237 rumbles were played from 20:35 to 20:54. Sniff was refused on both links ("kept
  active"), so this is not the flapping of "Rumble wears down the Joy-Cons' link"
  (2026-11-27).
- The service logs no motion values, so the stuck ring can't be read back. *Inferred:* the
  right Joy-Con's link stalled before its drop at 20:48:54, and Eden kept turning at the
  last rotation speed it had.
- **With the remote disconnected** (`bluetoothctl disconnect`, 20:54:13), playing on until
  21:30: no drop, 1,097 rumbles. Both Joy-Cons gave a steady 89 reports a second (2,662 to
  2,672 motion readings per 10 s on each from 20:54 to 21:09, `tools/dsu-watch.py`).
- *Inferred:* the Chromecast remote let go of its connection after a short while, so it was
  rarely connected during a game. The Google TV Remote stays connected, and its LE link
  takes radio time the two Joy-Cons' links need. The two remotes' connection intervals were
  not measured.
- Next (the user): play with the other pair of Joy-Cons and the remote connected, to rule
  out these Joy-Cons' hardware.

## Ring Fit's settings menu switches the ring off (2026-12-11, evening)

The ring stopped working again at 21:42, with no drop and the remote disconnected; the user
says it is a separate problem, and that a settings menu in the game behaves weirdly.

- The service at 21:42:10: "Eden no longer wants the ring", then subcommands `5b` and
  `22 00`; nothing turned it back on. The same happened at 20:47:06.
- Eden's log (started 20:41:55): at 309.2 s (20:47:04) and 3613.9 s (21:42:09) a library
  applet was started, title `010000000000100F`, `applet_id=23` (OfflineWeb), visible for 6
  and about 4 s. As it started, `SetPollingMode: Set polling mode 0` for device indexes 3, 0
  and 1, and no mode 4 afterwards. The game's own changes look different: at 437, 636 and
  733 s mode 0 and then mode 4 again within 30 ms.
- From Eden's source: `NPad::InitNewlyAddedController` (`hid_core/resources/npad/npad.cpp`)
  sets the polling mode to Active when a controller is set up, also when it is set up for
  the applet's resource user id. The polling mode belongs to the one `EmulatedController`
  and is shared, so the applet takes the ring away from the game, and the game doesn't know
  it has to ask again. *Inferred:* the weird settings menu is this OfflineWeb applet.
- **After the ring is off, the motion is wrong as well.** From 21:46 on, a third of the
  right Joy-Con's readings (the third of each report) had an acceleration of exactly 0, 0, 0
  while the gyroscope's stayed normal: 178 of 535 in 2 s. The Joy-Con goes on putting what
  its rail says (all zeros, nothing attached) in place of that reading after `5b` and
  `22 00`, and the service only takes that slot as the rail's while the ring is wanted. So
  Eden got the zeros as acceleration. *Inferred:* that, with no squeeze from the ring, is
  "slowly turning on screen, but not controllable".
- At 20:49 switching the right Joy-Con off and on brought the ring back: the pair formed
  again and "Eden wants the ring" followed.

## Jellyfin's Back repeated after it left (2026-12-12)

The user: stuck on the home screen; "trying to open anything immediately jumps back to the
shell".

- 09:01:40 Netflix pressed (Jellyfin's key), Jellyfin started. Its page logged network
  errors at 09:01:42 (`Failed to fetch`, `AxiosError: Network Error`). The server answered
  in 20 ms at 09:08 and its container had been up 5 hours.
- From 09:01:45, Jellyfin called `LeaveApp` once, then 13 times in the next second and 16 or
  17 times in every second after that: 5,497 calls until it was stopped at 09:07:54 (by
  Claude, `systemctl --user stop jellyfin-desktop`). The shell left whatever app was on
  screen each time. Each call is a new `busctl` process (`scripts/leave-to-shell`), which
  systemd logged as a notification it doesn't take.
- That rhythm is Jellyfin's own repeat of a held input (`InputComponent.cpp`: first repeat
  after 650 ms, then every 60 ms). The input was Back: at the start screen it calls the
  web client's `exit()`, which is our `LeaveApp`.
- At 09:08 nothing was held: the remote's event device had no key down
  (`EVIOCGKEY`) and sent nothing, and neither X server had a key down (`XQueryKeymap`).
- *Inferred:* Back pressed at 09:01:45 left Jellyfin while the key was still down. The shell
  took the screen and the keyboard focus, so the key's release went to the shell, and
  Jellyfin's repeat, which only a release stops, ran on. With a release before the shell
  takes the focus (a short press) nothing happens, which is why it isn't seen every time.
- Fixed in the player (`apps/jellyfin-desktop/patches/repeat-stops-without-focus.patch`,
  agreed with the user): its repeat stops at the next tick once it has no focused window.

## The TV offers Pass Through for games (2026-12-12)

Now and then, on a wake, the TV asks: "Do you want to change the settings from 'Digital
Sound Output' to 'Pass Through' to minimise audio delay while playing game?" The user
couldn't bring it about at will.

- The machine tells the TV its picture is a game: gamescope sets the HDMI connector's
  `content type` to `Game` (`drm_info`; `allm_mode` Disabled, `allm_capable` 0). So the
  TV treats every input from it as a game, and offers the lower audio delay.
- Nothing on the machine's side marks the moments: the screen wake at 09:15:44 logged what
  every wake does (the TV woke, the HDMI link was gone for 8 s, sound set up again).
- The sound setting it asks about is the one set to PCM on 2026-11-27 ("HDMI sound through
  the TV"), when output and input were both changed at once, so which of the two emptied
  the TV's audio block wasn't learnt. Now: the ELD lists LPCM, 2 channels, 32–192 kHz,
  16–24 bits, and PipeWire plays to "HDMI / DisplayPort Digital Stereo (HDMI)".
- The prompt came once more that morning. The user then set the TV's Digital Sound Output to
  Pass Through and the HDMI input's audio format to Bitstream, the setting that gave an
  empty audio block on 2026-11-27. Now (10:29, after the link came back at 10:26:45) the
  ELD lists four formats: LPCM up to 8 channels at 32–192 kHz, E-AC-3 8 channels at 48 kHz,
  AC-3 6 channels at 32–48 kHz, and Dolby TrueHD 8 channels at 44.1–192 kHz. PipeWire
  still plays to the same stereo sink. *Inferred:* the TV now knows the soundbar's formats
  and passes them on. Whether the prompt stays away isn't known yet.

## A cable from the TV to the machine's Ethernet port (2026-12-12)

The user connected the TV's Ethernet port to the machine's (`enp5s0`, Realtek RTL8111).
The TV stays off the internet; the machine's own network is the Wi-Fi (`wlan0`).

- The link came up at 09:15:51, 100 Mbit/s full duplex.
- NetworkManager's default profile ("Wired connection 1", DHCP, connect automatically)
  asks for an address, gives up after 45 s and starts again, all day. Each round adds and
  removes the port's IPv6 link-local address, which avahi logs as joining and leaving
  mDNS on `enp5s0`.
- Nothing reaches beyond the machine: no address on `enp5s0`, IPv4 and IPv6 forwarding off,
  the only routes through `wlan0`.
- Looked at without changing anything, during the 45 s that the port has its IPv6
  link-local address:
  - The TV is at `fe80::4253:8cff:fe03:88cb` (Ethernet `40:53:8c:03:88:cb`). It answers
    ping, but not the all-nodes multicast ping.
  - None of 1,080 TCP ports (1 to 1024 and the usual media and control ports) is open
    over IPv6.
  - Over mDNS it announces AirPlay ("[LG] webOS TV OLED55G64LW", `_airplay`, port 7000,
    model `OLED55G64LW.DEUQLJP`, firmware `p20.43.21.98`) at `169.254.153.208`: with no
    DHCP it took an IPv4 link-local address. So its services are on IPv4, which the
    machine can't reach until `enp5s0` has an IPv4 address too; adding one needs root.
- The user then added a NetworkManager profile for the port (as root): `tv-link`,
  `ipv4.method link-local`, `ipv6.method link-local`, `never-default` for both,
  `autoconnect-priority 10`, so it wins over "Wired connection 1". The machine took
  `169.254.98.96/16`. Routes: `169.254.0.0/16` and `224.0.0.0/4` through `enp5s0`; the
  default route still through `wlan0`; forwarding still off. The multicast route sends
  multicast that names no interface through the cable instead of the Wi-Fi (not checked
  whether anything on the machine relies on that).
- What the TV offers over IPv4. Open TCP ports (all 65,535 scanned): 515, 1205, 1262, 1302,
  1322, 1941, 2017, 2039, 3000, 3001, 7000, 7250, 18181, 36866, 50051, 50052.
  - **webOS second screen** (SSDP `urn:lge-com:service:webos-second-screen:1`, description
    on 1941): LG's local control interface, a WebSocket on 3000 and TLS on 3001 (3001
    answers HTTPS with 200). Not paired: pairing puts a prompt on the TV.
  - **DIAL** (description on 1322, apps at `http://…:36866/apps/`): `Netflix` 200,
    `YouTube` 403, others 404.
  - **DLNA MediaRenderer** (2039): AVTransport, ConnectionManager, RenderingControl, for
    playing a media URL on the TV.
  - **AirPlay** (7000, mDNS `_airplay`) and `_display._tcp` on 7250.
  - **LG Link** (1262, `urn:lge-com:service:webos-gramlink-service:1`, server
    `Linux/6.12.44-352`), and an LG TV device with `urn:lge:service:virtualSvc:1` (1302).
  - mDNS `_ghp._tcp` on 51300 (not open to a plain connect); 1205 and 2017 answer HTTP 412;
    515, 18181, 50051 and 50052 accept connections but say nothing to HTTP.
- **Pairing with the second screen interface** (wss on 3001, a throwaway client in `/tmp`
  on the machine, no library): the registration that open-source clients send (aiowebostv
  2.0.2, a manifest signed for `com.lge.test`) is refused: `403 Pairing rejected:
  blacklisted certificate detected`. The same manifest without `signed` and `signatures`
  (27 permissions asked for) brought up the TV's prompt, the user accepted, and the TV gave
  a client key. The key is kept in `~/.config/tvshell/lgtv-client-key` (mode 600) on the
  machine.
- Read through it:
  - `ssap://system/getSystemInfo`: model, receiver DVB.
  - `ssap://com.webos.service.update/getCurrentSWInformation`: 401 insufficient
    permissions (one the unsigned manifest doesn't get).
  - `getPowerState`: `Active`.
  - `getForegroundAppInfo`: `com.webos.app.hdmi3`, the machine's input.
  - `ssap://audio/getVolume`: volume 20 of 100, not muted, sound output
    `external_arc_sound_mode_sync`. The soundbar's level, which HDMI-CEC never gave
    ("The volume", 2026-11-27).
  - `getSoundOutput`: `external_arc`.
  - `ssap://tv/getExternalInputList`: HDMI 1 and 4 empty, HDMI 2 "LG Sound Bar", HDMI 3
    "Steam Machine".
- What else works with the unsigned pairing (10:40 to 10:50):
  - `ssap://api/getServiceList`: api, audio, config, externalpq, media.controls,
    media.viewer, pairing, settings, system, system.launcher, system.notifications, timer,
    tv, user, webapp, weeCustom.
  - `listLaunchPoints`: 13, among them Web Browser, Media Player, LG Sound Bar and Steam
    Machine (the inputs).
  - `ssap://settings/getSystemSettings`: picture (`pictureMode` `expert1`, `backlight` 28,
    `contrast` 85, `brightness` 50, `energySaving` `auto`) and sound (`soundMode`
    `standard`, `soundOutput` `external_arc`).
  - `ssap://system.notifications/createToast`: a toast showed on the TV.
  - `ssap://audio/setVolume` (to the same 20) and `ssap://tv/switchInput` (to HDMI_3,
    where it was): both accepted.
  - `getPointerInputSocket`: gives a second WebSocket for pointer and button input.
  - `com.webos.service.tvpower/power/turnOffScreen` and `turnOnScreen`
    (`standbyMode: active`): the picture went off (power state `Screen Off`) and came back.
    The HDMI link stayed up the whole time: gamescope and cecd logged nothing. A screen
    turned off by CEC standby drops the link (every screen wake so far logged it).
- **Wake-on-LAN**, after the user turned on the TV's "wake on Wi-Fi": `ssap://system/turnOff`
  at 10:48:50; cecd saw the soundbar's audio address go (5 to 0) at once. The TV kept
  answering ping for the 20 s of waiting. A magic packet for `40:53:8c:03:88:cb` to
  `169.254.255.255` (UDP 9 and 7, sent from `169.254.98.96`) at 10:49:10; at 10:49:11 the
  soundbar's address was back, and the control interface said `Active` 4 s after the
  packet.
- More, 10:50 to 10:55:
  - `getSystemSettings` needs `keys`; a whole category is refused ("keys are mandatory").
  - `ssap://settings/setSystemSettings` (backlight): 401 insufficient permissions. Settings
    can be read, not written, with this pairing.
  - `ssap://audio/getStatus`: volume and mute. `listApps`: every app with its details.
    `ssap://config/getConfigs` with `tv.model.*`: the model's configuration (for example
    `instantBoot` `quickStartPlus`, `edidType` `TrueHD`, `supportFreesync` true).
    `connectionmanager/getinfo`: the Wi-Fi, wired and P2P hardware addresses.
  - **Subscriptions push changes at once**: subscribed to `ssap://audio/getVolume`, the
    volume came 20, 21, 20 within a second of each button press;
    `getForegroundAppInfo` and `getPowerState` subscribe too.
  - **Buttons through the pointer socket** (a second WebSocket at the path the TV gives
    out, text frames `type:button\nname:VOLUMEUP\n\n`): VOLUMEUP and VOLUMEDOWN worked.
  - LG's alert dialogs run a call when they close, with the TV's own rights
    (`system.notifications/createAlert` with the `luna://` URI and its params as a
    button's `onClick`, `onclose` and `onfail`, then `closeAlert` with the `alertId` it
    returned). Older open-source clients used it to change settings; the current
    aiowebostv no longer has it. Tried at the user's word (about 11:05):
    `luna://com.webos.settingsservice/setSystemSettings` with picture `backlight` 40, then
    28. Both alerts were accepted and closed, and reading the setting back gave 40, then
    28. So settings can be changed this way. What a call returns doesn't come back.
    The user saw each alert on screen for a few frames. Again at 10:58:22 with backlight
    80 for 6 s, then 28: the picture got clearly brighter (the user).
  - To write settings without the alerts: paired again, unsigned, asking for 37
    permissions (the 27 before and the 10 of the signed part, among them `WRITE_SETTINGS`
    and `WRITE_NOTIFICATION_ALERT`). The prompt came, the user accepted, a new key came
    back (`~/.config/tvshell/lgtv-client-key`; the first one kept as
    `lgtv-client-key.unsigned`). Still 401 for `ssap://settings/setSystemSettings`, for
    `ssap://com.webos.service.apiadapter/settings/setSystemSettings` and for
    `getCurrentSWInformation`; `ssap://com.webos.settingsservice/setSystemSettings` is
    404. *Inferred:* an unsigned app gets the basic set whatever it asks for. Left to try:
    LG's IP Control (TCP 9761, switched on in a hidden network menu; not open now).
  - The hidden menu's code, 82888, can't be typed with the TV's own remote (it has no
    digits). Pressed through the pointer socket instead (buttons `8`, `2`, `8`, `8`, `8`,
    0.4 s apart, the names aiowebostv lists for digits): on the Network page, on the
    Wired Connection page, and on the Internet Connection page with "Wired Connection
    (Ethernet)" highlighted, nothing visible happened. DOWN then UP on the Wired Connection
    page moved the highlight and back (the user), so the socket's buttons do reach the
    settings menus.
- **Security of the interface, noted by the user.** Any host on the TV's network can pair
  with one easily-accepted prompt that doesn't say what is asking: on a normal home LAN
  that is a real weakness (LG should name the requester and make the prompt harder to
  accept, the way an OAuth consent screen does). It is fine here only because the link is
  as closed as it gets: a single cable to gabecube, no route on or off it, reachable only
  by whoever already has gabecube's ssh key.
- **Decision on a signed manifest (the user).** The full interface (writing settings
  directly, the few 401 reads) needs a manifest signed with an LG certificate the TV
  hasn't blacklisted. LG signs that block once with a private key that never leaves LG and
  is never fetched at pairing: the TV checks the signature against certificates in its own
  firmware, offline, so a signed app keeps working with no internet (until a firmware
  update blacklists its certificate). A current, unrefused signature exists as a constant
  inside LG's own apps and could be extracted. The user is willing to use one, on these
  terms: it lives only on gabecube, never committed and never left lying around reusable;
  whatever depends on it is disabled without it; the README says to obtain your own. Not
  done, and not needed for now — the alert workaround already writes settings, at the cost
  of a dialog flashing for a few frames.
- **What the open world knows (web, 2026-12-12).**
  - The blacklist is a security fix, not an accident: the public `com.lge.test` signed
    manifest was part of a published webOS root/RCE chain ("signed manifest replay"), so
    firmware 43.x refuses it with the 403. A valid non-blacklisted signed manifest is
    therefore exactly the capability LG patched — security-sensitive material.
  - On webOS 25/26 an unsigned manifest pairs but never gets `WRITE_SETTINGS`. The tier is
    tied to the signature itself, not to which permissions are asked for — which is why our
    unsigned re-pair asking for all 37 still 401'd (aiowebostv #728, deezid: moving the
    signed permissions into the unsigned array didn't restore it either).
  - No open-source project has a non-blacklisted signed manifest. None has extracted one
    from a real LG app; every client either falls back to unsigned (losing writes) or uses
    the alert trick. So on this firmware there is no public path to direct `WRITE_SETTINGS`.
  - The alert trick we built is the state of the art, arrived at independently: the HA
    thread's final form is the same `createAlert` + `luna://…/setSystemSettings` `onclose`
    + `closeAlert` by `alertId`, needing only `WRITE_NOTIFICATION_ALERT` (credit @sfortis,
    home-assistant/core#180025; verified there on firmware 33.31.68 and on webOS 26). Two
    refinements to fold in if we keep using it:
    - deezid reports the minimal **onclose-only** alert (empty message, empty button) is
      *not visible on screen*. Matched and confirmed on our TV (12:04): backlight 28 → 80
      → 28 through `createAlert` (message `" "`, one empty-label button, the `luna://` call
      only in `onclose`) then `closeAlert` by `alertId`, and the user saw no dialog at all,
      only the brightness change. Our earlier flash came from also setting `onClick` and
      `onfail`. So settings can be written invisibly after all; the signature is not needed
      for that.
    - **one luna call per setting key**: a combined `pictureMode`+`backlight` call left the
      TV on the wrong value; send each separately.
  - So a non-blacklisted signature would mean reverse-engineering a current LG app's
    register block — unproven that one is extractable (modern ThinQ may pair through LG's
    cloud, not a local signed SSAP register), and it is the patched capability above.
    With the invisible alert confirmed, this is now curiosity, not a need.
  - **Looked anyway, in LG ThinQ (`com.lgeha.nuts` 5.2.16232, from APKMirror; static read
    only, never run).** The app is cloud-first: MQTT to LG's cloud and the `thinq2` API run
    through nearly every dex, and privileged device control goes through LG's servers with
    the user's LG account — the Fitbit-style round-trip. It *also* bundles LG's Connect SDK
    for local webOS control (`ssap://`, `WebOSTV`, `getPointerInputSocket`, the register
    manifest with `com.lge.test` and `WRITE_SETTINGS`). But the only webOS manifest
    signature anywhere in the 22 dex decodes to `{"algorithm":"RSA-SHA256","keyId":
    "test-signing-cert","signatureVersion":1}` — the same blacklisted public cert. So there
    is **no non-blacklisted signature to extract**: LG doesn't gate privileged local control
    with a secret key, it moved that control to cloud+account and blacklisted the old local
    key. The signature path is a genuine dead end. Our setup — isolated cable, unsigned
    pair, invisible alert — already does everything the local path can, with no LG cloud,
    account or signature involved, which is the better outcome for privacy anyway.
  - **What ThinQ's own remote does (decompiled `com.lge.conv.thingstv.*` with jadx, static).**
    It does *not* use the legacy accept-prompt + client-key SSAP we use. Its remote
    (`SmartTVController` → `SmartTvServiceDelegate`, `TVPluginRemoteController`) pairs by
    **PIN code** and secures the TV connection with a managed **client certificate**
    (`CertificateController.prepareCertificate` / `requestCertificateUpdate`) — a stronger
    scheme that answers the easy-accept weakness. Onboarding is account-bound: the pairing
    `Step` enum lists `AccountStep`, `EulaStep`, `ServerRegistrationStep`, and a cloud
    `network/spatialpolicy/RegisterDevice` path. Connect SDK is still bundled for local
    SSDP/mDNS discovery, and a local transport exists (a "same network" dialog, the cert
    connection), but it is wrapped in account + cloud machinery and LG TVs keep a cloud
    link for out-of-home control. So the ThinQ remote is not a clean offline tool: it won't
    onboard offline, its cert is managed, and it falls back to LG's cloud off-LAN.
    (Per-command local-vs-cloud routing lives in a native/`libqs` delegate layer not traced
    here.) Net: nothing in ThinQ beats what the isolated-cable setup already does locally.
- **The TV's link-local address isn't fixed.** After a reconnect (seen 12:03) it had moved
  from `169.254.153.208` to `169.254.202.174`, same hardware address `40:53:8c:03:88:cb`;
  the old one went unreachable ("No route to host"). The pairing key is tied to the TV, not
  the address, so it still worked once pointed at the new one. A real integration must find
  the TV by its hardware address or over mDNS (`_airplay._tcp` carries its current IPv4),
  never a hardcoded IP.

## tvlink: the cable set up for good, and a service for the TV (2026-12-12, afternoon)

Decided with the user: a service of its own (`tvlink/`, not a class in the shell), and a
small DHCP server on the cable, so both ends have fixed addresses.

- **The cable.** NetworkManager hands out addresses only in "shared" mode, which also
  routes the other side out through the machine, so the port went to systemd-networkd
  (stock SteamOS, switched off; its shipped `.network` files match only container and VM
  interfaces). `tvlink/system/`: the port gets `192.168.77.1/24`, networkd's DHCP server
  offers one address, `192.168.77.2`, with no router, DNS or anything else; link-local and
  forwarding off; NetworkManager told to leave `enp5s0` alone. Installed by the user with
  sudo at 13:51. NetworkManager profiles and `/etc/systemd/system` links are on SteamOS's
  keep list already; `/etc/systemd/network`, NetworkManager's `conf.d` and firewalld's
  zones aren't, so tvlink adds them.
- Enabling networkd also enabled `systemd-networkd-wait-online` (and
  `systemd-network-generator`). With no link required for online, the wait could hold the
  boot up to its timeout; the install script now disables it.
- **The TV got no address.** After the TV was turned off and on, networkd offered nothing
  and logged nothing (debug log on, `systemctl service-log-level systemd-networkd debug`).
  A packet listener on `enp5s0` (AF_PACKET, run by the user as root) showed the TV asking:
  a DHCP DISCOVER every 5 s from `40:53:8c:03:88:cb`, from its link-local `169.254.87.99`
  mDNS and SSDP answers besides, and no OFFER going back.
- **The cause: SteamOS runs firewalld.** Its default zone, "public" (wlan0 in it), allows
  `dhcpv6-client`, `ssh` and TCP/UDP 1024–65535; a port in no zone falls into it, so the
  TV's requests to port 67 were dropped before networkd saw them. Fixed with a zone of the
  cable's own (`tvlink/system/tv-link-zone.xml`: `enp5s0`, service `dhcp`, nothing else).
  After the reinstall at 14:02 networkd offered `192.168.77.2` to the TV at once, the TV
  answered ping there at 14:03:38, and the service connected.
- **The service** (`tvlink serve`, a user unit wanted by `default.target`; the pairing key
  moved to `~/.config/tvlink/client-key`): connected at 14:03, learnt the TV's hardware
  address from the neighbour table, and reports power `on`, volume 20, app
  `com.webos.app.hdmi3`. Tried through `tvlink`: `screen off` and `on` (power went
  `screen-off` and back to `on`), `volume 21` and `20` (the property followed each),
  `settings picture backlight pictureMode` (28, `expert1`), `set picture backlight 28`
  through the alert, `input HDMI_3`.
- **Off and on through the service** (14:04 to 14:05). `tvlink off` at 14:04:55: the power
  state went `Active`/"Request Active Standby", `Active`/"Prepare Active Standby", then
  `Active Standby` within 0.3 s (the property: `standby`), and the app in front went empty.
  The connection stayed up through standby, as the TV keeps its network running with "Turn
  on via Wi-Fi". `tvlink on` at 14:05:24.021 sent the magic packet to `192.168.77.255`;
  `Active Standby`/"Prepare Power On", "LastInput Ready", "Screen On", then `Active` at
  .171 (on), and `com.webos.app.hdmi3` in front at .265: the TV was back with the
  machine's input 150 ms after the packet.
- Toolchain: `qt6-websockets` added to the image in a layer of its own, so the layer below
  stays as built and the version is the one SteamOS 3.10.1 has; `verify.sh` still matches
  gabecube (361 packages).

## The other Joy-Cons drop too; Ring Fit's heart-rate check (2026-12-13)

Ring Fit Adventure from 13:17, with the other pair of Joy-Cons (R `70:F0:88:03:DD:CE`, L
`70:F0:88:04:6D:7D`) and the Google TV Remote connected, to rule out the first pair's
hardware ("The Google TV Remote's connection drops the Joy-Cons", 2026-12-11).

- **The other pair drops as well.** The game refused sniff at 13:17:37 ("kept active"); the
  left Joy-Con dropped at 13:21:08, "disconnect reason: Unknown", last report 184 ms
  before. Its 2,669 reports lost on the radio count from 11:26, when it connected, most of
  it idle. The remote was disconnected at 13:21:36 (`bluetoothctl disconnect`), at the
  user's word ("Let's turn off that remote"). *Inferred:* the drops come from the remote's
  connection, not from either pair of Joy-Cons. The fix is not decided.
- **What Ring Fit asks of the camera.** The game switches the IR sensor on and off all the
  time (`ActivateIrsensorWithFunctionLevel`, function level 3, and `DeactivateIrsensor`,
  from 345 s on), around screens that may lead to the check. The camera itself only for the
  check after a level, "Postworkout check" ("Press your right thumb lightly against the
  Joy-Con", a 3-2-1 count): `RunTeraPluginProcessor` with **mode 5** and required MCU
  version **6.26** (13:46:54), and `StopImageProcessorAsync` when the user pressed Stop
  (13:52:04). No other processor was asked for. *Inferred:* the pulse is worked out by a
  plugin running on the Joy-Con's own MCU, and the game reads the plugin's results (the
  Tera plugin state has 0x12c bytes of plugin data), not a picture. How a Joy-Con is told to
  run it isn't known to us; the Switch's own `hid` system module, in the firmware dump on
  gabecube, is where it can be read.
- **The ring stayed off after the check.** Eden has one polling mode for the right
  Joy-Con: starting a camera processor sets it to IR (the service: "Eden no longer wants
  the ring", `5b`, `22 00`), and stopping one sets it to Active, not back to the ring. The
  game had switched the ring on at 254 s (`EnableJoyPollingReceiveMode`) and never asks
  again, so squeezes and pulls did nothing from then on. Fixed in our patch: the IR
  service remembers what the Joy-Con was doing when a camera processor starts and goes
  back to it when it stops. Tried at 14:08: the camera from 14:08:51 to 14:08:59, and the
  ring worked again after it ("Fix works"), "about a second of lag" first. That second
  was the service's: from "Eden wants the ring" (14:08:59.62) to the first question to
  the rail (`59`, 14:09:00.70) it waited for its timer's first second; the ring was there
  at 14:09:00.79. The rail is now asked as soon as the second processor is configured.
- With that (14:12), the lag was still there. The user's "lag" is the game answering the
  Stop button on the check, not the ring: the button at 14:16:23.463, Eden's
  `StopImageProcessorAsync` at 14:16:23.48 (186.641 s, Eden started 14:13:16.84), and the
  screen about a second later. The service did nothing on the Joy-Con this time: Eden let go
  of the ring at 14:16:16.96 and wanted it again at 14:16:23.48, but another of the ring's
  users held it on all along (the MCU was switched on at 14:13:11.5, before Eden asked at
  14:13:22), so the ring's values never stopped. *Inferred:* the game waits for something
  after asking the camera to stop. Eden's stop leaves the shared memory as the processor set
  it (mode TeraPluginProcessor, camera "Unconnected", internal status "Stopped"); what the
  game waits for isn't known. Tried next: stopping a processor set the mode in the shared
  memory back to none. The lag stayed ("Still lags"), so that went out again; the
  deployed Eden still has it until the next deploy. Left as it is for now: with the real
  camera wired up, what the shared memory shows comes from the Joy-Con's own state, and
  the lag can be looked at again then (the user: "we will probably have to wire it up to
  the real thing later anyway").
- Asking the rail at once right after the MCU is switched on: no answer for 3 s at
  14:13:11 (four rounds of three tries), then `2000` at 14:13:14.74; that was a fresh
  connection, which also took several seconds before.
- Eden writes its log to disk only on an error or when it closes: the file stopped at
  13:46:43 while the game ran, and the camera calls appeared after the user closed Eden.
  Read the log after closing Eden.
- The game is 1.0.0, from the cartridge dump; no update is installed in Eden. The user
  misses options of later versions, and finds squeezing the ring triggers too soon. The
  copy of the Switch's SD card (`~/Games/Emulators/Switch/sdcard/Nintendo`, 43 GB, 203
  items in `Contents/registered`) may hold the update; Eden's keys include `sd_seed`, so
  Eden could read it. Tried at 14:31: Eden's `sdmc/Nintendo/Contents/registered` (empty)
  replaced with a link to the copy's (139 files, the copy is from 2022). Ring Fit started
  as before: the same `main` build id (`BC4CCE89…`), no update patched in, and no error
  about the SD card's content in the log. *Inferred:* the update isn't in that copy (it
  may be in the Switch's system memory, or installed after 2022); not checked file by
  file, as nothing on gabecube decrypts them besides Eden. What Eden tells the game about the ring, against what
  was measured on it: rest 3700 (±120), full squeeze 6420 (measured 6217), full pull 980
  (measured 1474). The user calibration Eden reports keeps the checksums of Eden's own
  numbers (2280, ±2500).

## How the Switch runs the heart-rate plugin, read from its firmware (2026-12-13)

The user chose to read the Switch's own system software for the plugin's commands ("Yes,
read the firmware"), as no public source covers them: jc_toolkit and joycon-ircam-android
document the camera's picture mode (IR mode 7: registers, 300-byte fragments and their
acknowledgements) and list IR modes 8 to 10 as "hand analysis"; dekuNukem's notes have
the subcommands only.

- How it was read: the `hid` system module (program `0100000000000013`, which also runs
  the `irs` service) from firmware 22.5.0 on gabecube, decrypted there with its keys by a
  throwaway script through `openssl`, and only the unpacked code (`main`, 2.2 MB) copied
  off for Ghidra 12.2 (`AARCH64:LE:64:v8A`, base 0; the module's relocations are RELR, so
  pointers are already in place). Nothing of it is kept in the repository.
- "Tera" is Nintendo's name for the Joy-Con's MCU (`nn::xcd::TeraBase`,
  `TeraStateMachine`, `TeraUpdater`), and `nn::xcd::IrsensorBase` holds one processor of
  each kind: moment, clustering, image transfer, Tera plugin and DPD.
- **IR mode 8 is the Tera plugin**, not only hand analysis: data reports arriving in IR
  mode 8 go to `IrsensorTeraPluginProcessor`. The mode byte sent is 8 plus the plugin's
  own mode, so Ring Fit's mode 5 is IR mode **13 (0x0D)**. The other modes as the code
  uses them: 2 stop, 3 moment, 4 DPD, 6 clustering, 7 image transfer.
- **The command that starts a mode** is the usual MCU write (subcommand `0x21`), 0x26
  bytes: `23`, `01`, the IR mode, the number of fragments (image transfer only, else 0),
  the required MCU firmware as big-endian major and minor, a flag (image transfer only),
  then for the plugin the game's config: byte 9 is its byte 1 (`& 0x9f`: bit 7 and the low
  five bits), from byte 10 its bytes 2 and 3; the rest 0, and a CRC-8 over bytes 1 to
  0x24 at 0x25. Before it the MCU goes into IR mode and its firmware is read; after it a
  single `03 00…` report (the start of streaming, as for the picture with nothing
  acknowledged yet). The plugin's results need no acknowledgement.
- **The required firmware** comes from a table by the game's function level, not from
  the game's config: level 0: 3.11, 1: 4.18, 2: 5.24, 3: **6.26**, 4: 8.27 (major.minor
  in decimal; jc_toolkit's "5.18" is 5.24 written in hex). Ring Fit uses level 3. The
  module refuses to start a processor on a Joy-Con with older MCU firmware.
- **What comes back** in each `0x31` report, from byte 49: a type byte (`0x03` data; `0x13`
  status with the IR mode and firmware; `0x1b` register values), then for the plugin: five
  bytes and two 16-bit values the module keeps as the processor's state, **300 bytes of
  plugin data from byte 59** (byte 10 of the MCU's part), a sample counter at byte 359 and
  four bits at 360. The module hands the 300 bytes to the game as they are (the Tera plugin
  state's `plugin_data`, 0x12c bytes), so working out the pulse stays in the game.
- Logged at the next check (Eden and the service with more logging, deployed 14:55):
  Ring Fit's config is mode 5, required MCU 6.26, `unknown_1` 0x02, `unknown_2` and
  `unknown_3` 0. So the command to start it is `23 01 0d 00 00 06 00 1a 00 02 00…` and the
  CRC. The right Joy-Con (`70:F0:88:03:DD:CE`) answered the MCU's standby with the state
  report `01 00 ff 00 08 00 1b 06`: **MCU firmware 8.27**, new enough.
- How the module makes the game's state of it (its plugin state reader and the writer into
  the shared memory): the sampling number counts the states; the time goes up by 15 ms for
  every two steps of the plugin's counter (byte 310 of the MCU's part; half steps since
  the module sets a flag for firmware from 3.12 on, which Ring Fit's 6.26 is); the
  ambient noise level is the ratio of the 16-bit counts at 8 and 6 (above 0.6 high,
  above 0.4 medium, else low). In the shared memory: the number of states written, how
  many of six are filled, then six states of 0x140 bytes, each written at the count
  before it goes up (Eden's `Lifo` counts first).
- Built from this (decided with the user: "It does sound like it will cut through all the
  layers"): the service runs the camera mode a new `SetCamera` asks for and passes the
  MCU's part of each report back as `Camera` (protocol version 3); Eden's Tera plugin
  processor, an empty stub before, asks for IR mode 8 + its mode and writes those states.
  The camera's other modes come later, each on its own where it makes sense (the user:
  "Get the different modes working on their own, wherever it makes sense").

## The heart-rate camera's first try (2026-12-13, afternoon)

Deployed 15:13 (protocol version 3). At the check after a level, 15:42:10: the service
started mode 13 in 0.42 s ("camera runs in mode 13" at 15:42:11.05) on MCU firmware 8.27.
The user: the IR camera box was "checked for a split second", and "the camera part of the
joycon was lighting up". So the plugin ran and its results reached the game.

- **Data only in bursts.** The service asked for data once and again only after 500 ms
  without any: it logged "sent nothing for 500 ms" 49 times in the 49 s the camera ran, so
  the data came in short bursts after each request. Read again in the firmware: the `hid`
  module's request goes out from the IR object's state 0 and leaves it in state 7, and its
  plugin state reader, which runs for every sample, sets state 0 again whenever the last
  request went out (the event `IrsensorBase` signals after sending). So the Switch asks
  again and again, as fast as requests can go out. The service now sends the request in
  every report slot that rumble isn't using (not tried yet).
- **"Ring-Con Read Error".** After cancelling the check, and earlier whenever the Joy-Cons
  came back after losing the connection, Ring Fit said: "The user-data settings on the
  Ring-Con are corrupted. Use Adjust Ring-Con by entering Quick Play". The user calibration
  Eden's pretend ring reports carried the checks of Eden's own numbers (2500, -2500, 2280)
  with our ring's (2600, -2600, 3700). The check is CRC-8, polynomial 0x8d, from 0, over
  the value's two bytes, little endian: of all 2048 CRC-8 variants tried (every
  polynomial, start 0 or 0xff, reflected or not, final xor 0 or 0xff, either byte order)
  it is the only one that gives 228, 239 and 225 for Eden's three. Eden now calculates the
  checks for the numbers it reports (not tried yet).

Second try, deployed 15:50 (requests in every free report slot, the calibration checks):

- No "Ring-Con Read Error" mentioned by the user this time.
- The user: the check "now gets to the point where it would measure, but it immediately
  cancels out of the new screen. Holding my finger on the camera cycles between the
  countdown and the next screen canceling." The game asked for mode 5 once
  (`RunTeraPluginProcessor` at 158.7 s) and nothing else until it stopped it, so no other
  mode is involved.
- The data still stopped now and then: the service's "sent nothing for 500 ms" came in
  groups of two or three about every 4 s (15:53:42.7, 47.2 to 48.2, 51.7 to 52.2, 55.7 to
  56.7, 15:54:00.7 to 01.2, …), so about 3 s with data and 1 to 1.5 s without, a rhythm
  much like the user's cycle. *Inferred:* the game cancels the measurement when the
  plugin's data stops. Why it stops isn't known: the service now logs once a second what
  the MCU sent (reports by type, the plugin's counter, the start of the last data).
- The right Joy-Con dropped at 15:54:46 with the camera running ("disconnect reason:
  Unknown", 24 reports lost) and came back at 15:55:38 without the camera: the service's
  camera ended with the connection, and Eden had put the controller back in ring mode on
  its return. Eden now remembers the camera per player and asks again when the Joy-Con
  comes back; the IR service stops it explicitly when a processor stops.

## Ring Fit measures the pulse (2026-12-13, 16:05)

Third try, deployed 16:02 (the service summing up the camera's reports every second, the
camera restored after a reconnect). The user: "it canceled out of this screen once, but
then worked on the second try": **Pulse 127 / min, Moderate Exercise (70%)**.

- The camera ran 16:05:37 to 16:05:53. Its MCU sent about 89 reports a second (the link
  kept active): 23 to 27 a second with plugin data (type `0x03`, its part starting
  `03 00 0d`, then two 16-bit counts, `02 64` at 10 and 11), the rest `0xff`, which Eden's
  joycon_protocol calls "empty, awaiting a command". The plugin's counter (byte 310) went
  up 3 to 15 per data report, mostly 6 to 9.
- The data dropped to 1 to 14 reports a second at 16:05:40 to 41 and 16:05:44 to 45, the
  very seconds the game rumbled (16:05:39.5 to 41.1 and 16:05:43.8 to 45.3). Rumble took
  the report slots (one write every 30 ms at most), the data request went out only in the
  slots rumble left, so the MCU waited for a command (`0xff`) and the measurement
  cancelled. The rumble now goes with the data request while the camera runs.
- Tried, deployed 16:17: the check at 16:35:43 measured on the first try ("That seems to
  work"). 26 to 29 data reports every second for the 15 s the camera ran, none short.
- The shell's new "Disconnect remote" (hold Power) was used at 15:38:43: bluez let the
  remote go 3 s later, it was back 0.8 s after that, and a second time (15:38:51.9) it
  stayed away. From then on the remote was not connected.
- **A Joy-Con dropped all the same**, the right one at 16:36:15, 17 s after the camera
  stopped and 13 s after the ring was back: "disconnect reason: Unknown", 37 reports lost
  since 16:17:56, the last report 200 ms before, nothing unusual in the seconds before
  (rumble now and then). So drops happen without the remote too, though this was one in
  about 45 minutes of play.

## Ring Fit's update 5.0.0 (2026-12-13, evening)

The user put the update (`01002FF008C24800`, v327680, that is 5.0.0; an NSP of 500 MB) in
gabecube's home folder: "Supposedly there's a way for it to be added from the normal eden
ui, or it can find it somehow." Eden's interface isn't shown when the shell starts the game.

- Eden's source: `FileSystemController::CreateFactories` makes an `ExternalContentProvider`
  from `Settings::values.external_content_dirs` (`Paths\external_content_dirs` in
  `qt-config.ini`) whenever the system is set up, so also with `-g`; it scans each folder
  and its subfolders for NSP and XCI files, and the patch manager looks there first for a
  title's update. Nothing is installed into the NAND.
- Done 17:14, Eden closed: the saves copied to `~/apps/eden/user/save-before-update-5.0.0`
  (an update converts its game's save), the NSP moved to
  `~/Games/Emulators/Switch/ringfit/updates/`, and that folder made Eden's one external
  content folder (`qt-config.ini` copied to `qt-config.ini.before-updates` first). A
  folder of its own: the game's own folder also has `ROM.xci`, which a scan would read as
  well.
- The link from Eden's SD card content folder to the Switch SD card copy (14:31) is still
  in place; it found no update.
- Started from the shell's tile at about 17:20: Eden's log "ExeFS: Update (v0.5.0) applied
  successfully" and the same for the RomFS, `main` now build id `B0A94A27…` (1.0.0 was
  `BC4CCE89…`), and the game showed its "Update Notice" ("You can now use online features,
  set alarms for workout reminders, and more!"). The ring, the camera and the settings
  menu's fix are not tried on 5.0.0 yet.
- **Stuck at world 4's title card** ("World 04, The Nation of Sporta"; the game still
  rumbled, so it ran). Eden's log, read after the user closed it: at 382.7 s the game asked
  `IsAnyInternetRequestAccepted`, which Eden answers yes whenever the machine has an IPv4
  address and its airplane mode is off, then for its ID token cache, then had Nintendo's
  name server resolve `g2db19f00-%.s.n.srv.nintendo.net` (Eden: `EAI_AGAIN`), and then
  nothing more until it was closed at 638.8 s. 1.0.0 never asked. *Inferred:* 5.0.0's
  online features wait for a server that never answers.
- Eden's airplane mode switched on (`airplane_mode=true` in `qt-config.ini`, the file
  copied to `qt-config.ini.before-airplane` first), 17:31: the internet check then says
  no, and the game shouldn't try anything online.
- **Still stuck** at the same card ("Still getting stuck on that one"). This run's log:
  at the start (50.5 s) the game asked for the network, got no, asked `GetAppletInfo`
  (Eden: all zeros), Eden started a stub for "applet_id=00", and the game logged a
  "Userspace PANIC" and carried on. Entering world 4 (80.7 s): `SetConnectionConfirmationOption`
  on a new request, then nothing at all until it was closed at 214.6 s. Eden's `IRequest`
  (`core/hle/service/nifm/nifm.cpp`): `Submit` puts the request on hold and only
  `GetResult` moves it on, to accepted or invalid. *Inferred:* the game waits for the
  request's state to change after submitting it, as a Switch's own nifm changes it a
  moment later, and with Eden it never did; the first hang, with the internet reported,
  went the same way after its name lookup failed. Our patch now has `Submit` decide at
  once (accepted with a connection, invalid without) and signal the change. Airplane mode
  stays on.
- Deployed about 17:45: world 4 started ("Alright.. That's working").

## Ring Fit's settings menu sees the Joy-Cons as a pair (2026-12-13, evening)

The user, in the settings menu on 5.0.0: "it is using both joycons as if they were held in
hands"; "The rotated buttons and using the wrong stick is confusing." In the game itself
"The buttons and sticks behave correctly ... (using right joycon in the ring)". The menu
says "Navigate this screen using [stick] and [buttons] on the Joy-Con (R)".

- Eden with `SetNpadJoyHoldType` logged at info (deployed about 17:55): the game
  (applet resource user id 81) sets hold type 1, horizontal, at 9.4 and 10.7 s, then
  `SetNpadJoyAssignmentModeSingle` for player 1's right Joy-Con. The settings menu (82)
  sets none: `ApplyNpadSystemCommonPolicy` gives it Eden's default, which is the hold type
  of the program that was in front, so horizontal too.
- Eden's `NPad::SetNpadMode` splits the pair in the controller data of the program that
  asked (`GetControllerFromNpadIdType(aruid, …)`), and so does `Split` through our patch.
  The settings menu has data of its own, where the pair was never split. *Inferred:* on a
  Switch the split belongs to the controllers, and the menu would see a single right
  Joy-Con held sideways, as its hint says.
- Leaving the menu with "a button that opens the other game menu" (79.9 s): 0.02 s after
  the menu's window went away, `SetTerminateResult` with `0xffffffff` and a "Userspace
  PANIC", then the menu's `PushOutData` and `ExitProcessAndReturn`. The game went on (Home
  paused it at 88.9 s, it carried on at 91.2 s), so the break was most likely the menu's
  own process on its way out; which process broke isn't in the log. The same break came
  once at the start of an earlier run (50.8 s), also without the game stopping.
- **The white screen** came when the user ended the session: the game saved (`Commit`,
  111.6 s), started a network request (`SetConnectionConfirmationOption`, 112.8 s) and
  logged nothing more until it was closed at 565 s. The same kind of wait as world 4, past
  the fix for that one. Eden now logs its network service at debug level
  (`log_filter="*:Info Service.NIFM:Debug"`, the settings copied to
  `qt-config.ini.before-nifm-debug` first) to see where it waits.
- Reproduced with that (Eden started about 18:20): every request is settled at once now,
  at the start (40.0 s), after a save (61.0 s) and at the session's end (85.2 s), each
  `Submit`, two state changes, `GetRequestState` and `GetResult` twice. After 61.0 s the
  game went on and opened its web menu three times; after 85.2 s it called no service at
  the info level, nor the network service at debug, until it was paused at 91.9 s. So it
  waits on something else. Next: debug logging for the services an online feature may
  use (accounts, applets, BCAT, friends, notifications, play reports, SSL, sockets, time;
  `log_filter` in `qt-config.ini`).
- Reproduced with that (about 18:16): the session's save at 82.8 s, then the game asked for
  the calendar time once a frame (two calls every 16.7 ms), `CheckAvailability` (accounts)
  at 83.9 s, the network request at 83.97 s settled as before, and from then until it was
  paused at 92.4 s nothing but the calendar time, once a frame. The game runs, renders and
  calls no other service while the screen stays white. Not known what it waits for; 5.0.0
  added alarms for workout reminders, and the time read every frame may belong to that
  (not checked).
- Next, the user's choice ("Let's try airplane mode off first"): airplane mode off again
  (about 18:25), so a request is accepted and the game's attempt to reach Nintendo fails
  on its own; the detailed logging stays on.
- Same white screen (Eden started about 18:20:29): the save at 94.2 s, `CheckAvailability`,
  the request accepted, the sockets registered, `IsAnyInternetRequestAccepted` (yes),
  `EnsureIdTokenCacheAsync` (Eden's is complete at once, with success), the name lookup of
  `g2db19f00-%.s.n.srv.nintendo.net` refused (`EAI_AGAIN`), `HasDone` at 95.40 s, and from
  then only the calendar time once a frame until it was paused at 113.3 s. Before that the
  game answered the Joy-Con's presses with a rumble each (up to 18:22:02); after it, presses
  (18:22:14 to 18:22:43) got no rumble. So with or without the internet reported, the game
  ends up in the same state: its frame loop runs, it takes no input, and it calls no
  service. *Inferred:* one of its own threads waits for something that never comes; what,
  the logs can't show.
- The session is saved before the white screen (`Commit` each time), so closing the game
  from the shell then loses nothing.
- Airplane mode back on (about 18:35): the same result, and the game doesn't try to reach
  Nintendo.
- Next, the user's choice ("Let's debug this"): Eden's GDB stub switched on (`use_gdbstub`,
  port 6543, which it opens on every address; the settings copied to
  `qt-config.ini.before-gdbstub` first), to see what each of the game's threads waits on at
  the white screen. A debugger attaching pauses the emulation; reached through ssh.
- Eden's log written as it goes, at the user's asking ("making the log flush without
  exiting eden"): Eden flushes its log file only for an error or when it closes, unless
  `flush_line` (Miscellaneous) is on; switched on. The clock service's debug logging, two
  lines a frame, taken back out of `log_filter`.
- With the stub on, Eden waits at "Launching…" until a debugger attaches. The stub doesn't
  support detaching, and gdb quitting while attached sends `k`, which Eden answers by
  stopping the game (`ShutdownEmulation`): that ended the first try (156 s). So one gdb
  stays attached for the whole run, through an ssh tunnel, and takes its commands from a
  file (a throwaway script in the scratch folder).
- With the debugger on, Eden suspends the main thread of every new process for the
  debugger (`KProcess::Run`, `SuspendType::Debug`), not only the game's: opening the
  settings menu (a library applet, its own process) locked the game, which waited for the
  menu (18:33, 93.3 s).
- The user: "that white screen only happens when entering the settings menu, then the
  normal menu and then quitting". So the menu is part of it, and it broke ("Userspace
  PANIC") on its way out every time. Our patch now holds only the application for the
  debugger (`KProcess::Run`, and a break in `svc_exception.cpp`), and every break logs the
  process it came from (deployed about 18:45).
- **Caught** (Eden started 18:47, gdb attached through the tunnel): settings menu, then
  the normal menu, then quitting. At 109.0 s, 0.03 s after the menu's window went away, a
  break "in process Application (0x01002ff008c24000)": the game itself, thread
  `DownloadThread`, PC `0x82daa4d4` in `nnSdk`. Its abort information names
  `temp:/Icon0128`. The frames, by frame pointer: the game (`Billy.nss`, loaded at
  `0x801a3000`) at `0x809de280` lists its icons, formats `Icon%04d` and calls `0x80a04ef0`,
  which formats `temp:/%s` and calls through its import stub `0x8172b8b0` (GOT `0x8241e7a8`)
  `nn::fs::CleanDirectoryRecursively(char const*)` (nnSdk `+0x657d0`, by the module's own
  symbol table), whose last instruction is the call to abort: the call failed, and the
  SDK's file system aborts on a failure the program doesn't handle. (The code was read from
  a dump of the running process, kept in the scratch folder only.)
- Why it failed: Eden's `SaveDataFactory` empties all temporary storage
  (`nand/temp`) in its constructor, and `FileSystemController` makes one for every process
  it registers (`RegisterProcess`) and every save data controller. The settings menu is a
  process of its own, so opening it wiped what the game had just put in its temporary
  storage for the menu (the icons), and the game, cleaning up after the menu, found the
  folder gone. Its download thread died there, and quitting waits for that thread: the
  white screen. On a Switch temporary storage is empty at the application's first use, not
  at every process. Our patch now empties it once per run (not deployed yet).
- The settings menu's pages also showed parts **upside down** (the user: "This specific
  menu's graphics flash an upside down version sometimes"; a photo of the exercise log
  with its lower half mirrored). Not looked at; most likely how Eden draws that web
  applet.
- Afterwards (about 19:05, Eden closed): the GDB stub off, `log_filter` back to
  `*:Info` (`flush_line` stays on), the fix deployed. Airplane mode had been off since
  18:35 although the file said `airplane_mode=true`: setting it false for the test, Eden
  wrote it back on closing as a default (`airplane_mode\default=true`), and then only the
  value was changed, which Eden ignores. Both lines set now.
- Tried (about 19:10): settings menu, the normal menu, quitting: "No more white screen. It
  exits properly". The log has 20 breaks, all the menu's loading of its NROs, none a panic.

## Eden's patch as a patch set (2026-12-13, evening)

The user: "we should separate the patch into a patch set and consider what could go
upstream", and "Realistically, we could have those as Git commits too". Done as one
commit per change on a branch `gabetv` in `build/src`, built in the index from the
working tree so nothing rebuilt (a throwaway script), and exported with `git format-patch`
into `patches/`: six fixes to Eden itself (`nifm`, `fs`, `irs`, `hid`, `hidbus`,
`debugger`), each of which applies to plain v0.2.1 alone, and three of ours (`GabeTV:`
controllers, the Tera plugin processor, the hold type logging). Replayed with `git am` on a
fresh checkout of v0.2.1 it gives the same tree as the branch
(`f3cb85b997d2f08348737f16a57e15bb141a9662`). Eden's version string now says `gabetv`
(its build id comes from the branch name).

## What the settings menu sees of the controllers (2026-12-13, evening)

Before fixing the menu's view of the Joy-Cons (the user: "Let's log more. It's better than
guessing."): `NPad::UpdateControllerAt` sets the style on the one `EmulatedController` of
a player, shared by every program, so the menu may well get the single right Joy-Con as
player 1 and the left one as player 2, rather than the pair. The diagnostics commit now also
logs, at info, every applet resource user id registering, the styles each supports, every
npad set up or disconnected for each (style, assignment, which halves of a pair), and
every `SetNpadMode` (deployed about 19:35).
- Read after one visit (about 19:40). The game (aruid 81), after its `SetNpadMode` (single,
  right): npad 0 style 7 (right Joy-Con) assignment 1 (single); npad 1 style 5 (pair) with
  only the left half. Each settings page (aruids 82 and 83, one per page): npad 0 style 7
  but assignment 0 (dual), npad 1 style 5 with **both** halves marked there. So the menu
  saw player 2 as a whole pair held in hands. Eden keeps the halves and the assignment per
  applet resource user id, and an applet's controller appearing starts from the defaults;
  on a Switch they are the controllers'.
- Fix, a commit of its own among the fixes to Eden (`hid: Give an applet the controllers'
  assignment as another applet has it`, applies alone to v0.2.1): a controller appearing
  for an applet (`RequestPadStateUpdate`) takes the halves and assignment from an applet
  that already has it set up. Not in `InitNewlyAddedController`, which a `SetNpadMode` of
  the applet's own also goes through: there the copy would undo the applet's own change.
  Moved next to the other `hid` fix in a separate worktree, so the build's files weren't
  touched. Deployed about 19:50.
- Tried (about 19:55): "That seems the same as before". The log: each settings page
  (aruids 82 to 84) now gets the controllers exactly as the game has them (npad 0 right
  Joy-Con, single; npad 1 pair style with only the left half). So the halves and the
  assignment weren't what the user sees; the fix stays (it is what a Switch does), the
  cause is still open.
- The user, exactly: "Left joycon stick moves the cursor. Right joycon stick does nothing.
  Right joycon buttons are rotated as if it was held in hand. A confirms, B goes back,
  etc. I would expect X to confirm, A to go back, etc." And of the Switch: the menu "was
  a bit special on the switch too. It definitely doesn't recognize the ring con gestures."
- Eden's source: the system's view of a controller (`NpadSystemExtState`, written next to
  the style's own state in `NPad::OnUpdate`, which Eden's comment thinks only libnx reads)
  is the raw state. System applets read its left stick and its buttons: the right
  Joy-Con's stick (its right stick) went unread, the left Joy-Con's moved the cursor, the
  buttons came as held upright. The game reads the right Joy-Con's own state and turns it
  itself (it works in the game). Fix, another commit among the fixes to Eden (`hid: Turn a
  sideways single Joy-Con in the system's view of it`, applies alone to v0.2.1): for a
  single Joy-Con of an applet holding Joy-Cons horizontally, the stick becomes the left
  stick, turned as held (right Joy-Con: x from its y, y from its -x), and the buttons are
  named by where they sit (right Joy-Con: X is A, A is B, B is Y, Y is X, SL and SR are L
  and R; left Joy-Con: its arrows the same way). Deployed about 20:10.
- Tried: "still the same". The turn applies only to an applet holding Joy-Cons
  horizontally, and the menu never sets a hold type; that it inherits the game's was
  assumed, not seen. The diagnostics commit now logs, for each applet and npad, its style,
  its hold type and whether its system view is turned, when that changes (deployed about
  20:20).
- Read after one visit: the game (81) npad 0 style 7 hold type 1 (horizontal), system view
  turned; the settings page (82) npad 0 style 7 hold type **0** (vertical), "as it is".
  `ApplyNpadSystemCommonPolicy` gives an applet `default_hold_type`, which
  `NPadResource::SetAppletResourceUserId` takes from the active applet when another
  becomes active; nothing in Eden calls that, so the default stayed vertical. On a Switch
  the system sets the active applet when the input moves. Fix, another commit among the
  fixes to Eden (`hid: Make the applet given input the active one for the npads`, applies
  alone to v0.2.1): `ResourceManager::EnableInput(aruid, true)`, which AM calls for the
  applet getting the input, now also makes it the active one. Deployed about 20:30.
- Tried: "Still weird". The log: the settings page (82) still hold type 0. Not known
  whether AM gives it the input at all, or in an order where nothing carries over; the
  diagnostics now log every applet made active (with its hold type then) and what
  `ApplyNpadSystemCommonPolicy` starts from (the default hold type, the active applet).
- Read after one visit: the settings pages (82, 83) were made active, each with hold type
  0, and their policy started from default hold type 0; the game (81) was never made
  active. AM registers every applet with its input on (`RegisterAppletResourceUserId(…,
  true)`) and gives the application its input that way only, so `EnableInput` never came
  for it. The commit now also makes an applet registered with its input on the active one
  (folded into it in a separate worktree; deployed about 20:55).
- Tried: "still the same". The log: the game (81) is now made active at its registration,
  sets hold type 1 while active, and yet the settings page (82), made active at its own
  registration, starts from default hold type 0. Something between the game's setting and
  the switch leaves the active data's hold type at 0; not seen where. The diagnostics now
  also log every active switch (from, to, the active data's hold type then) and every hold
  type set (and which applet is active then); deployed about 21:05.
- Read: the game (81) active from its registration, sets hold type 1 while active (9.3 and
  10.6 s); the settings page (82) registers at 79.80 s, the switch 81 -> 82 sees the
  active data's hold type 1, and still its policy at 80.20 s starts from default 0. Between
  them `NPadResource` sets the new applet up, and while that applet is the active one it
  takes the default from the active data, now the new applet's own (vertical). Made active
  at its registration was too early for an applet after the first. The commit now makes an
  applet active at its registration only while none is (the application at its start);
  later ones become active when AM gives them the input, after they are set up.
- Tried (about 21:10): "It does the right thing now". The log: the settings page (82) made
  active at 60.61 s from the game (81), its npad 0 style 7, hold type 1, system view
  turned. So three fixes together: the controllers' assignment for a new applet (0005),
  the applet given the input made the active one (0006), and the sideways single Joy-Con
  turned in the system's view (0007).
- The diagnostics commit taken out again at the user's word ("Let's take it out"), about
  21:15: the patch set is now eleven, the eight fixes to Eden and three of ours; rebuilt
  and deployed.
- The user also heard "some sound glitches switching between the menus". Not looked at.

## One layout for the app tiles (2026-12-14)

Home had two kinds of tile: a drawn logo and the name together in the middle, and Ring Fit's
picture across the top with the name under it. The user asked to try merging them, with the
second one's layout, and for the logos "a slightly different background than the rest of the
tile so the layout doesn't look wrong. Let's say something slightly brighter than the tile?"
All tiles now have the square at the top, `#2b363f` on the tile's `#1d252c`; a logo takes 0.6 of
the tile's width in it, as before. The loaded dot has its dark ring on every tile. Steam's
covers stay as they are, a full picture with no name.

The same evening, the real logos in place of the ones drawn in QML, as SVG files in
`shell/apps/logos/` (its README says where each is from). Jellyfin's is its project's icon for
dark backgrounds, unchanged. YouTube's is the user's export of the brand page's `.ai`, its
`viewBox` cut to the mark: the file has clear space around it, which would have made it
smaller than the others. The music player's is the drawn mark turned into SVG, until it has a
logo of its own. The visualizer has a picture like Ring Fit's: of twelve
screenshots of the preset on the TV just then, three seconds apart, the user picked the
second (the middle of the screen, without the preset's dark frame at the edges).

## The Pass Through offer comes even with Pass Through set (2026-12-14)

The prompt of 2026-12-12 ("The TV offers Pass Through for games") was back: the same words, on
the shell's Home, photographed by the user at 18:50 after the TV was woken at 18:48:28.

- The setting was already what it offers. The TV's `soundOutputDigital` (category `sound`,
  read through tvlink at 18:51) is `passThrough`, with `soundOutput` `external_arc` and
  `eArcSupport` `on`. The EDID saved at 18:48:39, before the photo, already had the four
  formats seen with Pass Through on 2026-12-12 (LPCM 8 channels, E-AC-3, AC-3, TrueHD). So
  setting Pass Through doesn't keep the prompt away.
- The user didn't answer it; they think it disappeared on its own.
- Nothing on the machine's side marks this wake: link lost, back after 8.4 s, lost again,
  back 1.6 s later, like most wakes since 12-12. The picture was there at 18:48:39, the
  soundbar's CEC address at 18:48:45; it comes back 6 to 9 s after the picture on other
  wakes too.
- *Inferred:* the TV decides in those seconds, when it sees a game picture but no soundbar
  yet to pass sound through to. Not tested.
- The connector's `content type` is still `Game`. gamescope's source (master) sets it on
  every modeset, with no option for it, so only a patched gamescope would change it.
- `ssap://tv/executeOneShot` gives a URL to a 960x540 JPEG of the screen. The one taken at
  18:51 shows the shell without the prompt; whether the prompt was gone by then or the
  capture leaves the TV's own dialogs out isn't known.

### The soundbar left after the next wake, and the TV's speakers played

The same evening the user tried to play something: the TV's sound output said HDMI ARC, but
the sound came from the TV's speakers. The soundbar is the LG NS90TY, on HDMI 2.

- 18:58:54: the shell's idle timer (10 minutes) sent the TV to standby. 19:06:51: woken. The
  TV took 16.9 s to come on, against about 12 s at 18:48.
- 19:07:10: the soundbar was on CEC (address 5). 19:07:11: the TV dropped the machine's HDMI
  link for 1.5 s, after it was already on. 19:07:26: cecd had the soundbar gone from CEC,
  with the TV on (it may have left earlier, from 19:07:11 on).
- It stayed away until 19:15:16. The music (from 19:12:26) fell in that time. PipeWire played
  to the HDMI sink throughout, so the machine's side was fine.
- 19:15:09 and 19:15:27: the HDMI link dropped twice more, the soundbar came back in between.
  19:16:24: the user put the machine to sleep, it woke 4 s later; the soundbar was back at
  19:16:38 and the sound was right again. Which of these brought the sound back isn't known.
- In cecd's log since 2026-12-12 10:00 this is the only time the soundbar left without the TV
  going to standby or the machine sleeping.
- Read at 19:18, working again: `soundOutput` `external_arc`, `audio/getVolume` says
  `external_arc_sound_mode_sync`. Not read during the failure, so whether the TV's own
  interface shows it isn't known. cecd's audio address (0 with the TV on) does show it.
- *Inferred:* the TV and the soundbar sometimes fail to agree on ARC after a standby, and the
  Pass Through prompt may come from the same trouble. At the prompt's wake (18:48) the
  soundbar did come back on CEC and stay, so that link isn't shown.

The user wants it caught faster next time, with more data, before changing anything. For that,
`system/sound-log`: it records each wake of the TV (what the TV says its output is, whether it
sees the soundbar, the formats in the ELD, the CEC messages cecd passes on) and, while the
soundbar is missing, the same every 10 s, with a message on the TV. It sends nothing on CEC by
itself in the first 30 s without the soundbar, so as not to disturb the TV and the soundbar
finding each other. Tried against a fake TV and cecd, then installed at 20:19. With the sound
working, the soundbar answers neither Give Device Power Status nor Give System Audio Mode
Status from the machine (timeouts at 19:18 with cec-ctl and at 20:20 through cecd; the
Philips answered the second one in 50 ms), so a timeout there says nothing.

## LG NS90TY soundbar: firmware check and radio module (2026-12-18)

- **Radio module:** the user disconnected the soundbar's internal Bluetooth/Wi-Fi module, which
  caused it to boot loop. Reconnected it; hardware workarounds are not wanted for now. If a
  reliable software root turns up later, the plan is to disable the radios in software.
- **Firmware check:** the user connected the soundbar to the internet briefly using a throwaway
  LG account on a separate throwaway Wi-Fi network, then disconnected it again. The app reported
  the "latest software version" (so it was either already current or updated automatically).
- **Visibility from the machine:** the soundbar's firmware version can't be read over HDMI-CEC,
  EDID/ELD, or the TV's webOS interface (`getExternalInputList`, `eim/getAllInputStatus`,
  `audio/getStatus` report only OSD name `LG NS90TY`, vendor ID `57489`, CEC power state, and
  `wowcastStatus: disconnected`). Back offline, `sound-log` saw it return cleanly on
  `external_arc_sound_mode_sync` with the same four ELD formats (`LPCM/8`, `E-AC-3/8`, `AC-3/6`,
  `MLP/8`). The TV's own firmware over mDNS (`enp5s0`) stayed `p20.43.21.98`.

## Joy-Con dropouts from Steam discovery; Ring Fit reconnect bug (2026-12-19)

- **Steam's Bluetooth settings page drops the Joy-Cons:** during Ring Fit with the remote
  disconnected, the Joy-Cons lost thousands of reports on the radio (4,290 on L / 16,997 on R in
  10 min, then 10,148 on L in 8 min, then 1,243 in 50 s with 741–2,144 ms gaps ending in a 20 s
  supervision timeout; normal sessions lose ~10–250). `bluetoothctl show` reported
  `Discovering: yes`, and `~/.local/share/Steam/logs/steamui_system.txt` showed
  `YldStartDiscovering` at 07:10:08 (when pairing `JLab GO Keys`) with no matching
  `YldStopDiscovering` — Steam had been left on its Bluetooth settings page under the shell,
  keeping inquiry/LE scanning active for over 10 hours. Leaving that page returned
  `Discovering: no`.
- **Ring Fit stuck on "press a button on the left Joy-Con" after reconnect:** commit `8cbc661`
  changed `TvControllers::Split` so the split-off Joy-Con (`seats[target]`) got
  `JoyconLeft`/`JoyconRight` instead of `JoyconDual`. Eden's `NPad::SetNpadMode` places the
  split-off half at Player 2 in `JoyconDual` style with only `is_dual_left_connected` set
  (because Player 2 is still in Dual assignment mode). On reconnect, `OnControllers` ran `Apply`
  for Player 1 (triggering `Split`), and on the next iteration `Apply` for Player 2 saw
  `JoyconDual != JoyconLeft`, disconnected Player 2 and reconnected it as `JoyconLeft` (`Apply:
  Player 2 holds controller style 6: connected`), which Ring Fit ignored. Restoring
  `seats[target].style = NpadStyleIndex::JoyconDual` lets `Apply` leave Player 2 as
  `SetNpadMode` set it up.

## A voice for the Assistant button (2026-12-21)

The goal: what is said into the remote becomes a prompt for an LLM, with facts about it (question
or statement, who said it), answered in GLaDOS's voice. Until there is an LLM, she repeats it.
The design and the steps: `assistant/DEVELOPMENT.md`.

- **Decided with the user:** mostly English; the TV's sound dips while the button is held (rather
  than pausing what plays); voice clips may be stored on gabecube for testing. Of the tone of
  voice, what matters is question or statement.
- **Recognizer: Parakeet Ultra** (0.6B, a post-trained Parakeet TDT v3, CC-BY-4.0), int8 through
  sherpa-onnx 2.0.4. Its card gives word error rates on FLEURS of 3.55 % English, 9.97 % Czech and
  11.57 % Swedish. Cohere Transcribe 2 Nano (14 languages) has neither Czech nor Swedish; Parakeet
  Redux (ternary, smaller) is weaker in noise by its own card.
- **Measured on gabecube**, with music playing and no game, each a fresh process with prebuilt
  sherpa-onnx, run with `nice`:

  | | Audio | Time to compute | Peak memory |
  |---|---|---|---|
  | Parakeet Ultra, 4 threads | 14.0 s | 0.68–0.73 s | 1.1–1.2 GB |
  | Parakeet Ultra, 6 threads | 14.0 s | 0.56–0.62 s | 1.1–1.2 GB |
  | Parakeet Ultra, 4 threads | 3.2 s | 0.17 s | 1.0 GB |
  | GLaDOS voice (Piper), 4 threads | 3.1–3.2 s made | 0.11–0.12 s | 0.26 GB |
  | VoxLock, 2 threads | 14.0 s | 2.9 s | 0.2 GB |

  Loading Parakeet took 1.3 s on top.
- **VoxLock** (keeps one voice, given 3 s of it; Apache-2.0) on its own two-speaker sample:
  Parakeet wrote nonsense without it ("This pointer being previously insured in the king…") and a
  sensible sentence with it. One clip, from its author; singing is untested.
- **"?" from the intonation alone: not known.** Parakeet wrote "." for four sentences made as
  questions ("The movie is over?") by GLaDOS's voice and three Kokoro voices, and "?" for "What
  time is it", with or without the question mark. But the made questions don't clearly rise at
  the end (pitch measured), so this says nothing about real ones. Needs clips of real people.
- sherpa-onnx 2 no longer turns text into phonemes with espeak-ng. Its English word list
  (`lexicon-en-us.txt`) works with the GLaDOS voice: Parakeet understood what she said.
- **Taking out the TV's sound:** all of it comes from this machine, so the exact signal is known
  (the output's monitor, as the visualizer records it). LocalVQE (Apache-2.0, C++, CPU) is made
  for that. Not tried.
- An aside from the user: a "MIDI for voices", speech sent as very compact data and rebuilt in any
  voice at the other end. Not part of this.

## The voice assistant, step 1 (2026-12-21)

Built: the service in `assistant/`, and the shell sending it the remote's audio instead of playing
it back (vendored miniaudio went with that). Tried in a container with its own PipeWire and a null
output, on the workstation; not on gabecube yet, and with made speech, not a person's.

- The whole way works: press, dip to 40 % (24 dB down), text, her voice, volume back. Also a slip
  of the thumb, silence, a press during an answer, a press that is never released, and the service
  killed while the sound was down.
- **Pronunciation: espeak-ng instead of the word list** planned at first. With the word list
  sherpa-onnx leaves out what it doesn't know: "It is 21 degrees" lost the 21, "Rammstein" went
  missing. SteamOS has espeak-ng 1.52.
- espeak-ng 1.52 with `--stdin` drops the last letter if the input doesn't end in a newline
  ("degrees" became "degree", "ambitious" "ambit").
- sherpa-onnx's prebuilt C++ wrapper uses GCC's old `std::string` ABI: its C interface it is.
- The saved sound of the machine does contain what played, from a second before the press.
- Memory of the service: 20 MB at the start, 1.08 GB with the models loaded, 48 MB after they were
  unloaded five idle minutes later.

## The voice assistant on gabecube: the dip did nothing (2026-12-21)

First try with the real remote and a person, music playing. The user: it tells questions from
statements; the words are sometimes not exact, but it seems OK; the music didn't dip at all.

- **Questions:** three presses in a row gave 6 characters each, as question, question, statement.
  *Inferred:* the same word said in two ways, so Parakeet does hear the intonation. No recordings
  to confirm it.
- **The output's volume does nothing on HDMI.** At `wpctl set-volume 0.4` the sink's
  `channelVolumes` went to 0.064, but its `softVolumes` (what PipeWire applies) stayed at 1.0:
  the card's route claims a hardware volume (`volumeBase` 0, `volumeStep` 3.4e38), which HDMI
  doesn't have. The null output in the test container has a software volume, so it worked there.
- **What works: `softVolumes` on each program's stream** (`pw-cli set-param <id> Props`). On the
  music, measured at the output's monitor: −8.3 dBFS before, −32.1 during, −9.3 after. WirePlumber
  remembers a stream's `channelVolumes` (`~/.local/state/wireplumber/stream-properties`) but not
  this, so it can't get stuck. Now the dip lasts until she has answered.
- **The Google TV Remote's microphone is loud**, unlike the Chromecast remote's (7 % of full
  scale): five of eight presses reached full scale. Either it clips, or the decoding drifts now
  and then (its packets are 128 bytes, the old remote's 160). May be behind the inexact words.
  Needs a recording to tell.

## The remote's sound, and the word "weather" (2026-12-21)

Nine presses recorded on gabecube with music playing. The user: it has trouble with "weather", and
the microphone is noisy. Seven came out plausible; "Open the web." and "Open the winter." were wrong
(*inferred:* both were "Open the weather"). Corrects the suspicion in the entry before this one.

- **The decoding is right.** The Google TV Remote, unlike the Chromecast one, sends a SYNC on the
  control characteristic every 20 packets: `0a 02 <packet, 2 bytes> <predictor, 2 bytes> <step index>`.
  The shell ignores them (it logs them as "voice control message"). All 27 of them matched the
  shell's decoder exactly, so nothing drifts and no packet was lost.
- **Full scale is the button, not the voice**: a click in the last few milliseconds, from letting go.
  The speech itself doesn't clip. Turning the level down or cutting the click off didn't
  improve the words.
- **The noise at the start is the music**: about 200 ms at -45 dBFS until the dip is heard in the
  room, then -55 to -61. Speech is around -20. Leaving those 200 ms out changed nothing.
- **The remote stops sending the moment the button is let go.** In "Open the web." the "th" of
  "weather" had begun 25 ms before the end; the rest was never sent.
- **"Open the winter." is a close call for Parakeet**: with silence around it or the highs turned
  down it became "witter", with beam search "weather" in some of the variants.
- **Naming likely words settles it.** sherpa-onnx's hotwords work with Parakeet (beam search, and a
  `bpe_vocab` made from `tokens.txt` with minus the token's number as its score). With "weather",
  "Ring Fit", "Rammstein" and a few places of the shell as the words: at score 1 "Open the
  winter." became "Open the weather.", and "Play ring fit." "Play Ring Fit."; at 2 the cut-off one
  became "Open the weather." too. Fifteen made sentences meant to provoke it ("Open the web.", "The
  winter is cold.", "I wonder whether it works.", "The ring fits me.") stayed right up to 3; they
  were clean speech, so a real "Open the web." is still to be tried.
- **Question or statement flips on a single word**: "Testing." became "Testing?" when only 25 ms at
  the end or the silence around it changed. On whole sentences it held.
- **The recognizer knows when it is unsure.** `ys_log_probs` in sherpa-onnx's result has a
  probability for each piece of a word: "web" and "winter" 53 %, against 99 % for "web" in GLaDOS's
  clean voice and about 100 % for "microphone". The full stop of "Testing." got 44 to 46 %, the
  question mark of "Are we testing?" 96 %. Only for the words it chose: the C interface has no list
  of alternatives.

Then press-to-talk (model `01`), four presses, with a test program that was to send MIC_CLOSE 300 ms
after the button's `KEY_SEARCH`:

- The remote takes the model (`0b 01 00 02 01 …`), the press starts the sound (`04 01 02 <stream>`)
  and MIC_CLOSE ends it within 70 ms. But **nothing tells when the button is let go**: no
  `KEY_SEARCH`, neither down nor up. All four ran to the program's limit of 10 s. The on-request
  model (`00`) wasn't tried.
- **The cut-off is only a part of it.** With the whole word recorded, "Open the weather" was still
  "web" twice, and "wedding" once. In all three the button's click falls on the "th", 20 to 100 ms
  after the "wea", and the "er" is a breath about 10 dB quieter. Let go like that in hold-to-talk,
  the word ends at the click.
- Cutting the click out didn't help. **Other recognizers on the five "Open the weather" clips**, as
  recorded: Parakeet Ultra 0 right, Whisper small.en 2, Parakeet TDT 0.6B v2 (English only) 3,
  Whisper turbo 3. Their misses were "web", "wet", "red", "wood", "window". v2 was worse elsewhere
  ("Blay ring fit", "That's the" for "Testing"). Too few clips to choose by.
- The word list at score 1 fixed one of the five on these cuts, and more or fewer with other cuts
  of the same sound: it helps, but doesn't replace a clean end of the word.

## Tap, then talk (2026-12-21)

The user chose this over holding: tap, let go, speak, and listening ends by itself. Built with the
remote's press-to-talk model; tried with a stand-in for the remote, then on gabecube.

- **When is somebody finished?** 110 made recordings: five things said into the remote, 0.5 or 1.5 s
  after a tap's click, over the room's own noise, with music or two voices reading at -57 to
  -36 dBFS (the dipped music measured -57). Silence of 0.8 s was to end them:
  - Silero's detector alone: all right with music at any level and with the click. Voices keep it
    listening: at -57 half to four fifths of them, louder nearly all.
  - Only the level, relative to the voice: takes the click for speech, and ends before anybody
    has spoken.
  - Both, with Silero at 0.3 and 15 dB below the voice's loudest: never too early, all right with
    music, with voices 9 of 10 at -57, 8 at -50, 4 at -45, 1 at -40 and -36. At Silero's usual 0.5
    quiet speech was cut off early or missed when there were voices.
- **The recognizer needn't have the click or the silence cut off**: the same words with and without,
  mostly.
- **The whole way, in a container**: a program in bluez's place played recorded presses, as ADPCM, to
  the real shell and service. The microphone closed 0.8 s after the last word, after 5 s without
  any, at once on a second press and when the service was gone. A press while she spoke, or in the
  moment she finished, opened it again. From the last word to her answer: about 1 s.
- **On gabecube, nine presses:** "Open the weather." came out right the one time it was said. A
  second press ended the listening at once. The user: a few times "I didn't catch that" where it
  should have been something. That was two presses, both "nobody spoke". The voice was at -31 to
  -42 dBFS in the others, and the least to count as a voice was set to -45.
- **Quiet speech**, from the seven clips of that trial turned down: with -45, 4 of 7 were noticed at
  6 dB less and 2 at 10. With -55, and the sound made ten times louder for Silero, all at 10 dB
  less and 6 at 14; the 110 recordings went no worse than before. **The recognizer hears better
  than the detector**: it got words from 20 of 21 at 10 to 18 dB less, and none from an empty room
  or music. So a press where nobody seems to have spoken is recognized as well. Those presses are
  now saved like the others.
- **Not known yet**: whether the remote closes the microphone by itself after some time.

## Searching YouTube by voice (2026-12-21)

The user: with only the text, without an LLM, search in YouTube would already be good; it is the one
thing missed from the Chromecast, where it was switched off because it wasn't clear where the
voice goes. Decided: in YouTube everything said is a search, nothing else changes. Opening places
and apps by voice was offered and left for later.

- **`youtube.com/tv#/search?q=<text>`** opens YouTube's own search page with the results. Tried in
  the web app program in a container, signed out: from the home page, from another search and from
  an open video; the first result has the focus, so OK plays it. Back goes to the search page's
  keyboard, then to YouTube's menu, as after a typed search.
- **The whole way, in the container** with the real YouTube: a stand-in for the remote, the shell's
  assistant part, the service and the web app. "Open the weather." was searched for as "Open the
  weather" 0.1 s after listening ended; five seconds of silence gave "I didn't catch that".

## Voice search on gabecube (2026-12-21)

The user, signed in: search works and "Listening…" shows up. "Reggae" was heard as "Regarde", but
YouTube's own fuzzy search came close enough. Seven presses in YouTube: six searches, one where
nobody seemed to have spoken and the recognizer found no words either. Not saved, as recording was
off at the time.

## T3 Code's voice input compared (2026-12-21)

Read from the code of the installed version 0.1.11. It transcribes locally too, with a list of
models that includes ours (Parakeet Ultra), and recommends Parakeet Unified English 0.6B. Around the
model it has a word list (given to models that take one, otherwise a corrector replaces words that
are spelled or sound nearly the same), removal of "um" and the like, text that appears while
speaking, a silence filter with Silero, and an optional clean-up by an LLM that also sees the text
already written. Nothing found that ends the recording on silence, about background sound, or about
who is speaking.

Unified English (sherpa-onnx's int8 build) against Ultra on all 26 saved clips, on the workstation;
the times are for the whole set with loading:

| | Ultra | Unified English |
|---|---|---|
| "Open the weather", 6 clips heard wrong on the day | 0 right | 2 right, one of them the "letter" clip from after tap-then-talk |
| Punctuation | no end mark on 5 clips | also missing on 4 clips that Ultra punctuated, 3 of them sentences |
| "Talking to a machine feels a bit strange", cut off | "Talking to a machine field." | "Talking to a machine" |
| "Kitty cat." | right | "GD crap." |
| Time | 3.3 s | 4.0 s |

Not switched: question or statement comes from the punctuation, and the word list fixed the same
"letter" clip with Ultra. Worth another look when the test set is larger.

## Expected words, and opening things by voice (2026-12-21)

sherpa-onnx takes hotwords with each request, each with its own strength, so the list needn't be
fixed when the model loads. Compared with the shell's 10 places and apps and the 11 installed games
as the list, on the 26 saved clips and on 48 made ones (Kokoro's voices, half of them dulled and with
noise at 11 dB) that name something on it:

- **Strength 2 fixed all six "Open the weather" clips** that were wrong on the day ("web", "winter",
  "wedding", "letter"); strength 1 fixed three. Of the rest of the saved clips only punctuation
  changed: "Testing" got a question mark, "over some music" a full stop. That comes from beam
  search, not from the words.
- **No false hits**: 48 clips of sentences that were meant to provoke them ("Open the web.", "Open
  the letter.", "There were no witnesses to the crime.", "It takes two hours to get home.") at 1, 2
  and 3; at 3 "music" became "Music" once.
- "Play deaf trash." became "Play Death Trash.", also in the noisy one ("Play crash."). Names that
  were lost in the noise or that the made voice couldn't say (Jellyfin) stayed lost.
- One word with a letter the model doesn't have ("Žižkov") and sherpa-onnx uses none of them, with
  only a line in its log.
- Time on gabecube: 0.31 s a clip instead of 0.17 s.

One of the six shows the limit: sent through a made remote, which encodes it once more, it became
"Open the way." although the word was expected. For that the list can say what is heard instead.

Whole way in a container, with the real shell and service and a made remote: Weather, Photos,
Settings, YouTube and a game opened, "Open the window." was refused, "Are we testing?" and "Play some
reggae music." were repeated.

## Trimming voice commands (2026-12-25)

Without a real local LLM on `mikoshi`, voice commands for opening places, apps and games see
little or no use: with the remote already in hand, navigating is faster and voice commands only
slow it down. Where voice recognition helps today is YouTube search (typing with the remote in
YouTube's interface is clunky), then general text input, and later conversation once a local LLM
runs on `mikoshi`.

Removed: `OpenRequest`, `SetNames`/`Names`/`Open` on `local.assistant`, `openableNames`/
`openNamed`/`openRequested` in the shell, and the unused `SteamLibrary` `names`/`appId` helpers.
Kept: YouTube voice search (`Dictate`, `apps/webapp/VoiceSearch`), the speech recognition
pipeline (`TurnEnd`, `SoundDip`, `Recognizer`, `Recordings`), the editable word list
(`~/.config/assistant/words.txt`, hotwords and corrections, `assistant words`, now without shell
names or requiring the service to be running), and the GLaDOS repeat fallback plus TTS/`Answerer`
scaffolding (`Dictate` now skips loading GLaDOS's voice model).

## Global play/pause on the Star button (2026-12-25)

Correction to the 2026-12-10 entry ("A second remote: Google TV Remote (18D1:9451)"): the
button sending HID usage `c0186` (default evdev `KEY_SPREADSHEET` = 423) is the bottom-right
**Star** button (where the older Chromecast remote has Input). The existing hwdb entry keeps
mapping `c0186` to `prog3` (evdev `KEY_PROG3` = 202), which arrives on both X11 displays (`:0`
and `:1`) as `XF86Launch3` (keycode 210); standard media play/pause arrives as `XF86AudioPlay`
(keycode 172).

Decisions made with the user:

- Keep `c0186=prog3` in `90-chromecast-remote.hwdb` and grab both `XF86Launch3` and
  `XF86AudioPlay` in `BaseLayer` (no `/etc` update or remote reconnect needed).
- Ignore Eden / Switch games (do not involve the remote because of the Joy-Con dropout issues;
  `mediaControls` defaults to `!mprisName.isEmpty() && !alwaysResume()`).
- Keep the screensaver running when pressing Star for background playback (no `idle.wake()`).
- Control foreground playback (non-music videos, movies, shows) only while on screen for now;
  off screen, Star controls background playback only (returning to paused foreground playback
  is left for later).

## Wake-on-WLAN and the immediate-wake race (2026-12-27)

Set up Wake-on-WLAN on `gabecube` (SteamOS `3.10.3`, build `20261217.100`, kernel
`7.3.9-valve1-1-neptune-73`, BIOS `F7F0108`).

- **Hardware and firmware:** `0000:06:00.0` Qualcomm `17cb:1103` (`ath11k_pci`, `qca2066 hw2.1`),
  MAC `b8:d0:8f:b6:63:3f` on `10.13.37.84` (`Pacho`, 5 GHz). Firmware from
  `linux-firmware-atheros 20260916-1` is `fw_version 0x11087fff`, `2025-07-16 10:46`,
  `WLAN.HSP.1.1-03926.13-QCAHSPSWPL_V2_SILICONZ_CE-2.52297.9` — the exact build affected by
  [ValveSoftware/SteamOS#3247](https://github.com/ValveSoftware/SteamOS/issues/3247)
  (spurious `WOW_REASON_PAGE_FAULT` wakes every ~35 min on average with WoWLAN enabled).
  Upstream `linux-firmware` has no newer generic `QCA2066/hw2.1/amss.bin` (the March 2026
  WoW page-fault fix went only to `QCA6698AQ/hw2.1` and `WCN6855/hw2.0/nfa765`; the
  October 2026 `QCA2066/hw2.1/nfa725` firmware is a separate `SILICONZ_LITE` build for
  `arduino,monza`).
- **Enabling WoWLAN:** Enabled Wake-on-WLAN in BIOS (`GPP6` / `0000:00:02.2` `*enabled` in
  `/proc/acpi/wakeup`), then set `802-11-wireless.wake-on-wlan magic` on the active `Pacho`
  NetworkManager profile (`d2b7da7b-a61d-4c5d-aa4a-29b28e2cffc0`; there is a second inactive
  `Pacho` profile `54aa6dbb-d492-4897-b4ca-8e85c418ba6d`). `iw phy0 wowlan show` reports
  `wake up on magic packet`, and `ath11k` flips `0000:06:00.0/power/wakeup` to `enabled`
  automatically.
- **Magic-packet test:** With `gabecube` asleep via `systemctl suspend` (55.5 s in `s2idle`),
  a UDP magic packet to `10.13.37.255:9` for `b8:d0:8f:b6:63:3f` woke it in 2 s:
  `0000:00:02.2 0→1`, `0000:06:00.0 0→1`, and kernel log
  `wmi wow wakeup host reason 10 WOW_REASON_RECV_MAGIC_PATTERN`.
- **`ath11k` WMI debug logging:** `debug_mask=2` (`ATH11K_DBG_WMI`) is needed for the kernel
  to print `wow wakeup host reason`, but while awake it emits ~800 lines/min of
  `wmi event diag`. `systemd-sleep` on SteamOS only checks `/usr/lib/systemd/system-sleep`
  (read-only), so `system/wake-log/tv-ath11k-wow-debug.service` (installed in
  `/etc/systemd/system/`, `WantedBy=sleep.target`, `Before=sleep.target`,
  `StopWhenUnneeded=yes`, `RemainAfterExit=yes`) sets `debug_mask=2` on suspend and back to
  `0` right after resume (after `ath11k_wow_op_resume` has already logged the wake reason).
- **Immediate wake-up race on manual Sleep:** Pressing Power or Menu → Sleep bounced the
  machine awake 0.05–0.34 s into `s2idle` four times in a row with `ACPI: EC: ACPI EC GPE
  status set` (`GPE 0x0A`, Chrome EC `GOOG0004:00`), `serio0`, `WOW_REASON_UNSPECIFIED`, and
  `cros_ec_lpcs` CEC errors (`message 4f a6 06 00 00 00 timed out`, `error writing CEC msg
  on EC: -16`). With the old Chromecast remote (`remoteMustLetGo = true`) `sleep()` always
  waited ~30 min after `screenOff()` before suspending, and idle sleep waits 20 min; with the
  Google TV Remote (`remoteMustLetGo = false`), `IdleController::sleep()` called
  `TvPower::setOn(false)` (`cecd.Standby(0)`) and `logind.Suspend()` 0 ms apart, catching the
  EC mid-CEC-standby while the LG TV took ~4 s to reach standby. Fixed by waiting 6 s after
  `setScreenSleeping(true)` before calling `logind.Suspend()`.
- **Workaround for SteamOS#3247:** On `PrepareForSleep(false)`, `IdleController` waits 150 ms
  and queries `journalctl -b -k -r` (~36 ms) back to the last `PM: suspend entry`. On
  `WOW_REASON_PAGE_FAULT`, it logs the event, keeps the screen and TV off, waits 30 s so
  Wi-Fi finishes reconnecting cleanly (avoiding the `MHI_CB_EE_RDDM` crash seen when sleeping
  within 2 s of resume), and suspends again unless user input arrives. Real magic packets
  wake the screen and TV normally (intended use: waking the TV remotely to work on the UI or
  play music). `wake-log.py` also summarizes `wow wakeup host reason` / `wow_pg_fault` into
  a `wifi wake:` line and drops the noisy `ath11k_pci` suspend lines.

## First overnight Wake-on-WLAN run (2026-12-27, morning)

Left `gabecube` asleep from `02:36` to `09:31` (~6.3 hours of actual sleep) with
`tv-ath11k-wow-debug.service` and the `IdleController` workaround active:

- **SteamOS#3247 confirmed on SteamOS `3.10.3` / kernel `7.3.9`:** 5 spurious
  `WOW_REASON_PAGE_FAULT` wakes, all with the exact same fault bytes (`4c be 8b 01`) as
  reported in #3247: at `05:08:53` (after 2 h 33 m), `05:59:43` (20 m), `06:45:23` (45 m),
  `06:48:21` (2 m 25 s), and `08:19:53` (1 h 31 m) — ~1 wake per 75 min of sleep. Zero Wi-Fi
  firmware crashes (`MHI_CB_EE_RDDM`); `tv-ath11k-wow-debug.service` toggled `debug_mask`
  `2 ↔ 0` cleanly on every cycle; `system/wake-machine.sh` woke it at `09:31:49`
  (`WOW_REASON_RECV_MAGIC_PATTERN`, SSH ready in 7 s).
- **One EC GPE bounce on re-sleep (`05:09:24` → `05:09:26`):** 30 s after the first page
  fault, `IdleController` re-slept, and the kernel aborted `s2idle` immediately (< 1 s,
  `ACPI: EC: ACPI EC GPE status set`, `WOW_REASON_UNSPECIFIED`) even though the TV had been
  off for 2.5 hours. Because that wasn't `WOW_REASON_PAGE_FAULT`, `IdleController` treated it
  as a real wake and turned the TV on for 30 min until idle sleep at `05:39`. The other four
  re-sleeps stayed asleep with the TV off.
- **Changes made:**
  - `IdleController` now also catches immediate (< 5 s wall-clock, measured with
    `QDateTime::currentMSecsSinceEpoch()` because `QElapsedTimer` pauses in `s2idle`)
    `ACPI: EC: ACPI EC GPE status set` bounces when sleeping with the screen off: keeps the
    screen/TV off, waits 30 s, and retries sleeping up to 3 times in a row.
  - Magic-packet wakes (`WOW_REASON_RECV_MAGIC_PATTERN`) now stay headless (screen and TV
    off, idle timer restarted) until user input or idle suspend, so remote tools and agents
    can wake `gabecube` with `system/wake-machine.sh` without turning on the living-room TV.

## Waydroid prerequisites

- Kernel has the Rust binder driver built in (`CONFIG_ANDROID_BINDER_IPC_RUST=y`,
  `CONFIG_ANDROID_BINDER_DEVICES=""`); `binder` is a registered filesystem. No `/dev/binder*`
  exists until binderfs is mounted (needs root). Untested whether Waydroid works with the Rust driver.
- `waydroid` and `lxc` are not installed; installing via pacman means unlocking the rootfs
  and redoing it after each update. `podman` and `distrobox` are present.

## Other notes

- HDMI-CEC: `cecd` runs as a user service, `/dev/cec0` exists, state `extended`,
  remote passthrough enabled. `steamosctl` has wake/suspend TV and `hdmi-cec-make-active`.
- No Flatpaks and no browser installed.
- Current monitor: the connector lists a 3840x2160 mode, but gamescope's usable list tops
  out at 2560x1440@60, and our full-screen windows were 2560x1440. *Inferred:* 4K is only
  available below 60 Hz through the old switch/monitor. Irrelevant once the G6 is in.
- Audio: one sink, HDMI to the monitor (`A409U`); the soundbar hangs off the monitor's analog out.
- Present tools: `xprop`, `xdotool`, `xwininfo`, `gamescopectl`, `cec-ctl`, `ir-keytable`,
  `evtest`, `python3` (with tkinter and GTK3), `podman`, `distrobox`.
- Steam Controller held without pressing anything (2026-11-21): the shell's screensaver ended
  with no button event on Steam's virtual pad. Ignoring the left stick outside the awake state
  fixed it. *Inferred:* a resting thumb on a trackpad (or stick drift) moves the virtual pad's
  stick; don't treat stick input as a deliberate press.

## Open / untested

- Does Steam rewrite `GAMESCOPECTRL_BASELAYER_APPID` on notifications or downloads finishing?
- Remote: wake via a USB IR receiver or CEC; does the remap survive an OS update;
  does the dongle reclaim the remote if both are powered.
- How to give a Wayland window a real app ID with `--expose-wayland`.
- How gamescope's "derived from cgroup/process hierarchy" app-ID lookup is triggered. It
  worked for the Steam-launched shortcut, but not for our own X windows on `:0` or `:1` with
  `SteamLaunch AppId=<id>` in their own or a parent's command line, nor in an
  `app-steam-app<id>-*` scope, nor for a GTK X11 window with `_NET_WM_PID` set.
  *Inferred:* Steam assigns it for programs it launches. For programs we start ourselves,
  `STEAM_GAME` is the only method that works.
- With our shell as a non-Steam shortcut: Steam menu/QAM behavior, downloads, idle/suspend.

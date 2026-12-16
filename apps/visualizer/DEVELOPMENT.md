# visualizer: development

A music visualizer, as a program the shell starts and shows like the web app
(`../../shell/DEVELOPMENT.md`, Managed apps). libprojectM draws Milkdrop presets into a Qt
Quick item; the sound is what the machine plays, taken from the HDMI output's monitor. It
offers every preset of the pack; the viewer marks the ones they like as good and turns off
the ones they don't, and the good ones change by themselves when the song changes. Why it
is built this way, what projectM is and what it did on the machine: the log, "A music
visualizer".

## The parts

| File | What |
|---|---|
| `main.cpp` | Qt Quick on OpenGL 3.3 core (what projectM draws with), the program's folder and its files, starts QML or the check |
| `Main.qml` | The window: the full view, the caption, the keys, the OK panel, when to change by itself, being shown by the shell |
| `Browser.qml` | The browser: 16 presets at a time, live |
| `VisualizerView.*` | libprojectM in a `QQuickFramebufferObject`: the preset, the sound, drawing |
| `ProjectMSupport.*` | What projectM needs from Qt (GL functions), and catching what it logs while a preset loads |
| `SoundCapture.*` | A PulseAudio record stream on the default sink's monitor |
| `PresetLibrary.*` | Every preset, the marks on them, what the check found, and which one is shown |
| `PresetCheck.*` | `--check`: every preset loaded and drawn offscreen, measured |
| `TrackWatcher.*` | When the song changes, in any MPRIS player on the session bus |
| `visualizer.service` | The user service the shell starts |

From `../../shared`: `TvShared.App` (`OnScreen`, `ShellClient`, `quitOnTermination`) and
`TvShared.Input` (`GamepadInput`, `FreshKeys`).

On the Steam Machine:

```
~/apps/visualizer/
    visualizer          the program
    app.json            manifest for the TV shell
    icon.jpg            screenshot of "EoS + Phat - locus interactii b2 phat edit 02"
    lib/                libprojectM-4.so.4
    presets/            preset packs, one folder each: cream-of-the-crop/
    textures/           the images presets use (Milkdrop's texture pack)
~/.local/share/visualizer/
    marks.json          the viewer's marks
    checks.jsonl        what the check measured, a line per preset
```

The packs are not in this repository: their presets were released under no licence, and
the texture pack names none either. `deploy.sh` downloads them from pinned commits of
projectM's repositories.

## Presets and marks

`PresetLibrary` finds every `.milk` file under `presets/` (9,791 in Cream of the Crop; its
four "! Transition" presets, fades to black, are left out). A preset is:

- **good**: shown when the visualizer changes by itself;
- **off**: never shown again;
- **broken**: projectM couldn't load it at all, marked by the program and skipped;
- or unmarked.

Nothing else leaves a preset out. One projectM loads with parts replaced (below), or that
the check found doubtful, comes later, not never: what looks good is the viewer's to judge.

`marks.json` holds them by path under `presets/`, starting with the pack's folder, and is
written on every change:

```json
{
    "good": ["cream-of-the-crop/Particles/Grid/Stahlregen & flexi + Geiss + Rovastar - Tides_3.milk"],
    "off": [],
    "broken": {"cream-of-the-crop/...milk": "projectM's message"}
}
```

Marks on presets that aren't there are kept, so a pack can be taken away and brought back.

There are two ways through the presets one by one, each a shuffled order: **the good ones**,
and **everything** not off or broken: unmarked ones first, the check's doubtful ones after
them, good ones last (it is for finding new ones). Left goes back along the order. At its
end the order is shuffled again. It opens on the good ones once there are any, otherwise on
everything. With no good ones left, it goes back to everything. The browser has an order of
its own (below).

## How it works

- **Drawing.** `VisualizerView` is a `QQuickFramebufferObject`. Its renderer, on Qt Quick's
  render thread with Qt's context current, makes the projectM instance with
  `projectm_create_with_opengl_load_proc`, so projectM gets its GL functions from Qt's
  context. Each frame it hands over the sound, calls `projectm_opengl_render_frame_fbo` into
  the item's framebuffer, resets Qt Quick's GL state (projectM leaves its own), and asks for
  the next frame. With `running` false (not on screen) it stops asking, and the last frame
  stays.
- **Presets.** `preset` names a `.milk` file. Changing it loads that file: the first one at
  once, later ones with a soft transition of `transitionSeconds`. projectM's own changes are
  off (preset locked, no hard cuts): when to change is the program's. A preset projectM
  can't read is reported (`presetFailed`) and what was shown stays; the library marks it
  broken, and the window goes on to the next. A shader or equations that don't compile
  don't fail the preset: projectM puts in a plain default and only logs it. `LoadLog`
  catches the warnings and errors projectM logs on the render thread during the load (all
  of the compiling happens inside it), and such a preset is reported as `presetFlawed`, for
  the log; it stays shown. Images not found are logged the same way but don't count: the
  preset still looks much as made. With `transitionSeconds` 0 a new preset cuts in. Loading
  compiles shaders (3 ms usually, 40 at most), so when many views change at once, one of
  them loads per frame and the others draw their old one until the next.
- **Changing by itself.** Only among the good ones, and only while on screen. `TrackWatcher`
  listens to `PropertiesChanged` of every MPRIS player on the session bus: a player's new
  title or artist is a new song (each player's song at the start is known, so starting
  isn't one; a player that comes later starts with a new song). A new song brings the next
  good preset, unless the last change was less than 20 seconds ago (songs skipped one after
  another). Without a new song, the next one comes after five minutes (a stream, a long mix).
- **Sound.** `SoundCapture` records `@DEFAULT_MONITOR@`, the default sink's monitor, through
  libpulse, which PipeWire serves: float, stereo, 48 kHz, in 10 ms fragments (without asking
  for them, PulseAudio delivers about two seconds at a time). The stream's thread keeps the
  last second in a buffer; each view's renderer reads what is new since its own cursor each
  frame and passes it to `projectm_pcm_add_float` in pieces of what projectM takes per call.
  So the browser's 16 views follow the one capture.
- **Keys.** Left and Right: the previous and the next preset. Up: good, or not any more.
  Down: off, and on to the next. OK (or the controller's menu button): the panel. `ShellClient`
  takes Back: it closes the panel, goes from the browser's full view to its grid and from
  the grid to the full view, or asks the shell to take the screen back (`LeaveApp`).
  The controller is read with `GamepadInput` while the window is on screen; `FreshKeys`
  keeps the key that opened it from acting in it.
- **Caption.** The preset's name, where it is in its pack and its mark show for six seconds
  after it changes or is marked, then fade: nothing may stay still on the OLED. While going
  through everything, a line under it says what the keys do.
- **Panel.** Switches between the good ones and everything, opens the browser, and turns the
  last preset turned off on again; in the browser, it does what the keys do there and moves
  by folder. It closes after ten seconds left alone.
- **Window.** X11, full screen, `WM_CLASS` `visualizer`. The shell tags it `0x7E000005` and
  shows it from the Visualizer tile on Home.
- **Stopping.** systemd stops it with SIGTERM, a normal quit through `quitOnTermination`.
- **In the shell.** It plays nothing, so it has no MPRIS player. While it is on screen and an
  app plays, idle counts it as watching. Left, it closes after a minute.

## The browser

`Browser.qml`: 4×4 `VisualizerView`s filling the screen (960×540 each on the TV's 4K, as
many pixels as one full view), each a projectM instance of its own, all fed by the one
`SoundCapture`. The order is `PresetLibrary::browseOrder()`, taken when the browser opens so
places stay put while it is open: everything not off or broken, folder by folder (the pack
sorts its presets by kind), and in each folder the ones the check found nothing against
first, then the flashing ones, calmer first, then those with parts replaced. The 16 cells
stay; paging changes their presets, which cut in (`transitionSeconds` 0).

- The d-pad moves the selection by one or by a row, onto the next page past the edge. OK
  released opens the selected one in the full view (`browsingFull` in `Main.qml`, the same
  view as outside the browser); held 0.6 s, the panel. The remote has no other free key for
  it, so holding is what it has; the controller's menu button opens the panel too.
- The controller's Y and X (`GamepadInput::yPressed`, `xPressed`) mark the selected one
  good and off (or on again); LB and RB (`shoulderPressed`) jump by folder.
- A preset turned off stays in its cell, dimmed, until the browser opens again.
- The grid is drawn only while it is on screen and not covered by the full view.
- The names, the marks and the selection frame fade 8 seconds after the last key, like the
  caption: nothing may stay still on the OLED.

## The check

`visualizer --check [--limit N] [--results FILE]` goes through every preset without a
window, so going through everything wastes less of the viewer's time. It draws on an
offscreen context (`QOffscreenSurface`, on gamescope's X display) at 512×288, with its own
clock (`projectm_set_frame_time`, 60 frames a second as fast as the GPU goes) and a made-up
beat, each preset from black. Per preset it writes a line to `checks.jsonl`: projectM's
failure or the problems it logged, the load time, and from the second second on the mean
brightness, how much of the picture changes per frame, and how often a second the whole
picture's brightness jumps by a tenth. The fields: `PresetCheck.h`.

It writes only measurements; `PresetLibrary` sorts by them (`checkDoubt`), so the limits
can change without checking again. Nothing is left out: doubtful presets come later, in the
browser and in everything. Doubtful: projectM failed or loaded it with a shader or
equations replaced ("problems", 233 in Cream of the Crop), or its brightness jumps three
times a second or more ("flashing", 2,523). Dark and still are measured but not used: they
didn't tell the viewer's good presets from the ones they turned off. What looks good is
hard to measure; the browser is for the viewer to see (the log, "Checking every preset" and
"A browser instead of a filter"). Presets already in the file are skipped, so it goes on
where it was stopped; a pack added later is checked by running it again. About 0.3 seconds per preset on the machine, so Cream of the Crop takes 45
minutes. Presets draw with random numbers, so the measurements differ a little
from run to run.

Run on the machine, in Gaming Mode, with gamescope's environment:

```sh
set -a; . /run/user/1000/gamescope-environment; set +a
~/apps/visualizer/visualizer --check
```

## Next

1. On the machine: which way up the picture is (projectM's framebuffer against Qt's), the
   frame rate, the mesh size.
2. Leaving with the music: after about ten seconds of silence, or the player pausing or
   stopping, the visualizer fades out and asks the shell to take the screen back.
3. Changing on a strong beat near the song change rather than at once.
4. Where it starts from: the screensaver while music plays, the power menu (the program
   doesn't need to know).
5. More for the check to sort by, from what the viewer turns off (the log, "A browser
   instead of a filter"): sudden changes in parts of the picture (steps, randomness), parts
   that stay still and lit (frames and grids: burn-in), dark with little going on, moving
   on silence, following every wiggle of the waveform, too fast.
6. Whether presets look calmer at 30 frames a second: Milkdrop moves a step per frame.
7. Later, presets of our own kind (the log, "Proposal").

## Open

- The delay from the machine's output to what is heard (HDMI, the TV, the soundbar): the
  picture may come before the sound. The program could hold the sound back by that much.
- `SoundCapture` doesn't reconnect after a failure
  ([#7](https://github.com/Dethware/GabeTV/issues/7)).
- Whether the marks belong in the repository too, as a list to keep or share.

## Build, deploy, debug

`./build.sh` fetches libprojectM at the pinned commit (`PROJECTM_COMMIT`, with its
projectm-eval submodule) into `build/projectm-src` the first time, builds it in the
toolchain image (`tv/toolchains/steamos-3.10:dev`) as a shared library without its playlist
into `build/projectm`, then the program, with the repository mounted so `../../shared` is
found. The folder for the machine is `build/visualizer/`; the program finds libprojectM
in `lib/` next to it (`$ORIGIN/lib`). libprojectM's source is mounted writable because
projectm-eval generates its parser into it.

`./deploy.sh` fetches the packs at their pinned commits into `build/packs/` the first time,
copies the program, the presets and the textures to `~/apps/visualizer/`, checks for
missing libraries, installs `visualizer.service` and restarts it if it runs.

- `./deploy.sh --log` follows its log. Logging categories: `visualizer.view`,
  `visualizer.sound`, `visualizer.presets`, `visualizer.tracks`, `visualizer.check`.

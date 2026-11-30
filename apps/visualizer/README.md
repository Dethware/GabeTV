# visualizer

A music visualizer for the TV: moving pictures that follow whatever the machine plays
(YouTube, Jellyfin, anything else). It draws Milkdrop presets with projectM, all of the
nearly ten thousand in projectM's "Cream of the Crop" pack. You mark the ones you like as
good and turn off the ones you don't; the good ones then change by themselves when the song
changes. The TV shell starts and shows it from its tile.

## Use

- Open it from the Visualizer tile on Home. Play music before or after: it shows what
  plays.
- It opens on your good presets, changing with each new song (and after five minutes of
  the same one). Until you have marked any, it opens on all of them.
- Left and Right: the previous and the next preset. Its name shows for a few seconds.
- Up: mark it good (Up again: not any more).
- Down: turn it off: it is never shown again, and the next one comes.
- OK: switch between your good presets and all of them, open the browser, or turn the last
  one you turned off on again.
- Back or Home: back to the shell. A minute after it is left, it closes.

## The browser

OK, then "Browse them all": 16 presets at a time, all of them moving to the music, so you can
compare them and find the good ones faster. They come folder by folder, as the pack sorts
them by kind, and in each folder the likeliest ones first (below).

- The arrows move the selection, on to the next 16 past the edge.
- OK opens the selected one full screen. There Left and Right go to the one before and after
  it, Up marks it good, Down turns it off and goes on, Back returns to the 16.
- On the controller, Y marks the selected one good and X turns it off (again: on again); LB
  and RB jump to the folder before and the next one.
- OK held (or the controller's menu button): the same in a menu, and the folders.
- Back leaves the browser.

A preset you turn off stays in its place, dim, until you open the browser again; then it is
gone from it. Names and the selection fade after a few seconds without a key.

Your marks are kept on the Steam Machine in `~/.local/share/visualizer/marks.json`.

## Checking the presets

So that the likeliest ones come first, the visualizer can try every preset by itself,
without showing anything. Those whose whole picture flashes, and those projectM shows with
parts of them replaced by plain defaults, then come after the others, in the browser and
when going through all of them; nothing is left out. It takes about 45 minutes for the whole
pack and uses the graphics card, so run it when nothing else is on. In a terminal on the
Steam Machine, in Gaming Mode:

```sh
set -a; . /run/user/1000/gamescope-environment; set +a
~/apps/visualizer/visualizer --check
```

It can be stopped (Ctrl+C) and goes on where it was when started again. What it finds is in
`~/.local/share/visualizer/checks.jsonl` and is used the next time the visualizer opens.

## Install

Build with `./build.sh` (needs the toolchain image, `../../toolchains`), then `./deploy.sh`
copies it to `~/apps/visualizer/` on the Steam Machine with the presets and their images
(projectM's "Cream of the Crop" and its texture pack, downloaded the first time) and
installs its service.

# music

The TV's music player: our own library from Navidrome on the home server, browsed and
played on the TV. It keeps playing when you go back to the shell, and the shell's top bar
shows what plays. Open it from the Music tile on Home.

## Use

- **The library:** Home, Albums, Compilations (the mixtapes among them), Artists and
  Playlists along the top. Left and Right move along them, OK switches, Down goes in.
  Home has rows of the albums played lately, added lately and played most. Sort, at the
  right, changes the order of Albums or Compilations: by name, by artist, recently added,
  most played. The player remembers the tab and the orders.
- **The player bar** along the bottom shows what plays: OK on it opens Now playing; then
  previous, play/pause, next, lyrics and the queue. Down past the end of a page, or a fresh
  Up at its top, goes into the bar (in the library, Back first takes you up to the tabs), and
  a fresh Down from the bar's buttons goes round to the top of the page; holding a direction
  stops at the screen edge. Up from the buttons reaches the line along the bar's top: Left
  and Right there seek (faster while held), and OK pauses and continues playback.
- **Hold OK** on an album, a track or a queue entry for what can be done with it: play it,
  shuffle it, play it next, add it to the queue, go to its artist or album; in the queue,
  play it now, move it (Up and Down, then OK) or remove it.
- **An album or a playlist:** its artist (OK opens their page), Play, Shuffle, or OK on a
  track to play from it.
- **Now playing:** the cover with Up next (the queue) and Lyrics beside it, the line being
  sung in white when Navidrome has synced lyrics. Down from the tabs goes into the lyrics:
  Up and Down go through them; with synced lyrics, OK jumps to where the chosen line is sung
  and plays from there.
- **Back** goes back a page, and from the library to the shell. The music plays on; OK on
  it in the shell's top bar pauses and continues it.
- Left paused for half an hour (Settings, Apps), the player closes. Opened again, it comes
  back paused where it was.

What it plays counts as played for the TV's user in Navidrome.

## Setup

The player signs in to Navidrome as the TV's own user. On the Steam Machine, make
`~/.config/music/navidrome.conf`:

```ini
[navidrome]
url=https://navidrome.peterix.cz
user=tv
password=the TV user's password
```

The password stays in that file, on the machine only.

## Build and install

```bash
./build.sh
./deploy.sh
```

`build.sh` builds in a container image of its own (the SteamOS toolchain with mpv), made on
first use. `deploy.sh` copies the program to `~/apps/music` on the Steam Machine with libmpv
next to it, and installs `music.service`, which the shell starts. `./deploy.sh --log`
follows its log. The shell needs deploying too, for its Music tile.

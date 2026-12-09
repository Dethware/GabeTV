# music

The TV's music player: our own library from Navidrome on the home server, browsed and
played on the TV. It keeps playing when you go back to the shell, and the shell's top bar
shows what plays. Open it from the Music tile on Home.

## Use

- **The library:** Albums, Compilations (the mixtapes among them), Artists and Playlists
  along the top. Left and Right move along them, OK switches, Down goes into the covers.
  Sort, at the right, changes the order of the albums: by name, by artist, recently added,
  most played. Now playing, at the far right, shows what plays and opens it.
- **An album or a playlist:** Play, Shuffle, or OK on a track to play from it.
- **Now playing:** OK plays and pauses, Left and Right go to the track before and after,
  Down goes into the queue, where OK plays the chosen track. Lyrics show beside the cover,
  the line being sung in white, when Navidrome has any.
- **Back** goes back a page, and from the library to the shell. The music plays on; OK on
  it in the top bar pauses and continues it.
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

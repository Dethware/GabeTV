# music: development

The TV's music player: it browses the library on Navidrome (mikoshi) and plays from it. A
program the shell starts and shows like the visualizer (`../../shell/DEVELOPMENT.md`,
Managed apps), with one difference: it keeps playing when it is left. It is the first
stage of the music project, which also moves playback between the TV, the phones and the
workstation; that project's player core will come from here once a second device needs
it, so the parts that aren't the TV's screens are kept apart (`navidrome/`, `player/`).

## The first version

It plays on the TV, with lyrics; tried first against a Navidrome of its own on the
development machine (the log, "The music player works"). Its screens are a first draft.
What it does:

- Signs in to Navidrome as the TV's own user.
- Browses Albums (the artists' own releases), Compilations (with the jwz mixtapes),
  Artists (album artists) and Playlists. Albums sort by recently added, most played and
  name.
- An album or a playlist: its tracks, Play and Shuffle; OK on a track plays from it.
- An artist: their albums.
- Now playing: the cover, the track, where it is; the lyrics, synced where they are; the
  queue.
- Plays gaplessly with ReplayGain, and tells Navidrome what it played (play counts).
- Saves its queue to Navidrome and loads it at start, paused: a closed player comes back
  where it was.
- An MPRIS player, so the shell's top bar shows it and the shell can pause it, and the
  visualizer changes with its songs.

Not yet: the folder view, release-type shelves, each person's own view (after user
profiles), search, favourites, editing playlists.

## The parts

| File | What |
|---|---|
| `main.cpp` | The window on X11 with its `WM_CLASS`, the config, the player, QML |
| `Main.qml` | The pages on a stack, Back, being shown by the shell |
| `LibraryPage.qml` | Tabs for Albums, Compilations, Artists, Playlists, Sort and Now playing, and a grid of covers under them |
| `AlbumPage.qml` | An album's or a playlist's tracks, Play, Shuffle |
| `ArtistPage.qml` | An artist's albums |
| `NowPlayingPage.qml` | What plays, its lyrics, the queue |
| `CoverTile.qml`, `TabButton.qml`, `PlainButton.qml`, `Format.js` | A cover in a grid, a tab, a button; times and counts as text |
| `navidrome/NavidromeConfig.*` | Where Navidrome is and as whom: `~/.config/music/navidrome.conf` |
| `navidrome/NavidromeClient.*` | Signed requests to the Subsonic API, and cover and stream URLs |
| `navidrome/Library.*` | The library's albums, artists and playlists, kept and refreshed; a page's album, playlist or artist (`Listing`), filling itself in |
| `navidrome/ItemModel.*` | A list of the API's objects as a model, for the library, a listing and the queue |
| `navidrome/AlbumView.*` | The library's releases or compilations, in one of the orders |
| `player/Player.*` | libmpv: the queue and changes to it, playing, the position, seeking; reports plays and saves the queue |
| `player/Mpris.*` | The MPRIS player on the session bus, for `Player` |
| `player/Lyrics.*` | The current track's lyrics: lines with their times and which one is sung now |
| `music.service` | The user service the shell starts |
| `Dockerfile`, `build.sh`, `deploy.sh` | The build image (the toolchain plus mpv), building, copying to the Steam Machine |
| `test/try.sh`, `test/drive.sh` | Trying it without the TV (below) |

From `../../shared`: `TvShared.App` (`OnScreen`, `ShellClient`, `quitOnTermination`) and
`TvShared.Input` (`GamepadInput`, `FreshKeys`).

On the Steam Machine:

```
~/apps/music/
    music               the program
    lib/                libmpv and what it needs that SteamOS lacks (as Jellyfin's)
~/.config/music/
    navidrome.conf      the server and the TV's user: its password, so it stays there
~/.config/systemd/user/
    music.service
```

## Navidrome

`navidrome.conf`:

```ini
[navidrome]
url=https://navidrome.peterix.cz
user=tv
password=…
```

Every request is Subsonic's token sign-in: `u`, `t` = md5(password + salt), `s` = the salt,
`v=1.16.1`, `c=gabetv-music`, `f=json`. One salt for the whole run: a cover's URL is then
the same every time it is asked for, and Qt Quick's image cache finds it (with a new salt
per request, every tile downloaded its cover again whenever it was made). Covers and streams
are URLs with these parameters, handed as they are to Qt Quick's `Image` and to mpv; neither
logs them (mpv's messages are kept to warnings and its own, without the file name).
Requests fail with a message for people, to the one that asked: a page shows its own.

- **The library** (`Library`): every album (`getAlbumList2`, `alphabeticalByName`, 500 at a
  time; the library has under 400), every album artist (`getArtists`) and every playlist
  (`getPlaylists`), kept for the whole run. A load updates the lists in place: rows change,
  come and go by `id`, and a grid keeps its place. Loaded at start, again half a minute
  after a failure, and when the player is shown more than five minutes after the last load.
  `AlbumView` splits Albums from Compilations by OpenSubsonic's `isCompilation` and sorts by
  name (`sortName`), artist and year, when added (`created`) or plays (`playCount`, left out
  for an album nobody played). Every mixtape has the same cover, so a tile always has its
  title under it.
- **An album, a playlist, an artist** (`Listing`): `getAlbum`, `getPlaylist`, `getArtist`
  when a page opens; the page owns it.
- **Playing:** `stream` with `format=raw`: no transcoding, mpv decodes everything in the
  library (mp3, flac, ogg, mp2, wav, m4a).
- **Lyrics:** OpenSubsonic's `getLyricsBySongId`. Navidrome answers from the files beside
  the tracks and the tags first, then from its lyrics plugin (LRCLIB and others). Synced
  lyrics are preferred over plain ones.
- **Plays:** `scrobble` with `submission=false` when a track starts (Navidrome's now
  playing), and `submission=true` once half of it or four minutes have played, whichever
  comes first. Only the second counts as a play.
- **The queue:** `savePlayQueue` (the tracks, the current one, the position) two seconds
  after the queue or the current track changes or playback pauses, and every half minute
  while it plays; `getPlayQueue` at start. Not on quitting: the service may be stopped any
  time, and signing a request while the application quit crashed (the log, "The music
  player works"). Other Subsonic clients of the same user see the queue too.

## The player

libmpv's client API, sound only (`vid=no`, so a cover inside a file isn't a video, and
`vo=null`). The queue is mpv's playlist of stream URLs; `Player` keeps each track's details
beside it as a model, and makes every change to both: playing a list, playing tracks next
(`loadfile … insert-at`), adding them at the end, taking one out (`playlist-remove`; the
current one: the next one takes over), moving one (`playlist-move`). Each entry has a number
of its own (`entry`), so the same track can be in the queue twice and the current entry is
known while entries before it come and go. Seeking goes to a position or by a step within
the track, never past its last second. The position reaches QML at most four times a second
while playing (mpv reports it far more often). `gapless-audio=weak` and `prefetch-playlist=yes` for
gapless albums, `replaygain=album`. mpv's events wake Qt's event loop
(`mpv_set_wakeup_callback`, then a queued call); `Player` observes `playlist-pos`,
`time-pos`, `duration`, `pause` and `idle-active`. A track that fails to load is skipped and
logged. mpv's warnings go to the log with URLs taken out. At the end of the queue the last
track stays current; Play plays it again.

`MUSIC_AUDIO_OUTPUT` sets mpv's `ao`, for running it where there is no sound server (`null`
in a build container).

## Trying it without the TV

`test/try.sh up` starts a Navidrome of its own in Docker on localhost (the version mikoshi
runs), with seven generated tracks: two albums with covers, a mixtape tagged as a
compilation, a synced `.lrc`. Its user and made-up password are written to
`build/test/config/music/navidrome.conf`. `test/try.sh run <name> <steps…>` runs the built
program in the build image with Xvfb and xdotool, on a session bus of its own, with mpv's
sound going nowhere, and takes the steps: keys, waits, screenshots, MPRIS reads and calls.
Screenshots and the log land in `build/test/<name>/`. `test/try.sh down` stops Navidrome.

## The pages

Each page is on a stack (`Main.qml`); Back goes one page back, and from the library to the
shell. Every page is moved through with the arrows and OK:

- **The library:** the tabs as the shell's top bar has its places: Left and Right move along
  them, OK switches, Down goes into the grid and Up from its first row back. Sort steps
  through the orders of Albums and Compilations: by name, by artist (then year), recently
  added, most played. All albums come in one list and are sorted and split here. Now
  playing, at the right while there is a queue, shows the track.
- **An album or a playlist:** Play and Shuffle under the cover; Right goes to the tracks.
  Choosing any of them plays and opens Now playing.
- **Now playing:** OK plays and pauses, Left and Right go to the track before and after
  (Left within the first three seconds; otherwise back to the start of the track), Down
  goes into the queue along the bottom. Synced lyrics keep the sung line in the middle;
  plain ones move along as far through them as the track is through itself.

## Being shown by the shell

- `WM_CLASS` `music`, `STEAM_GAME` 0x7E000006, unit `music.service`, MPRIS
  `org.mpris.MediaPlayer2.music`.
- Back on the library's top level asks the shell for the screen (`ShellClient`,
  `LeaveApp`). Home does the same from anywhere.
- In the shell (`../../shell/DEVELOPMENT.md`, Managed apps): a tile on Home; `audioOnly`,
  so leaving it doesn't pause it and its playing counts as sound, not as something watched;
  the top bar shows it while it isn't shown; it closes when it has been left paused for
  the time in Settings, Apps (half an hour at first), which the saved queue makes harmless.
  Starting a Steam game while it plays asks first, as with YouTube.
- The MPRIS metadata has no cover URL: it would carry the sign-in onto the session bus.

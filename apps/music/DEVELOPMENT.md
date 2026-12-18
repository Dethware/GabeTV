# music: development

The TV's music player: it browses the library on Navidrome (mikoshi) and plays from it. A
program the shell starts and shows like the visualizer (`../../shell/DEVELOPMENT.md`,
Managed apps), with one difference: it keeps playing when it is left. It is the first
stage of the music project, which also moves playback between the TV, the phones and the
workstation; that project's player core will come from here once a second device needs
it, so the parts that aren't the TV's screens are kept apart (`navidrome/`, `player/`).

## What it does

It plays on the TV, with lyrics. Its screens are on their second round (the log, "The music
player's screens, second round"), tried against a Navidrome of its own on the development
machine (below) before the TV.

- Signs in to Navidrome as the TV's own user.
- Home: rows of the albums played lately, added lately and played most. Then Albums (the
  artists' own releases), Compilations (with the jwz mixtapes), Artists (album artists) and
  Playlists, as grids of covers; Albums and Compilations each sort by name, artist, when
  added or plays.
- An album or a playlist: its tracks, its artist, Play and Shuffle; an artist: their albums.
- Now playing: the cover and the track, with Up next (the queue) and the lyrics (synced
  where there are any) as tabs beside them. The lyrics can be gone through by hand; a line
  of synced lyrics can be chosen to go to where it is sung.
- The player bar on every page: what plays, previous, play/pause, next, lyrics, the queue;
  the time so far and the length; seeking.
- Holding OK: what can be done with an album, a track or a queue entry: play it, shuffle it,
  play it next, add it to the queue, go to its artist or album; in the queue play it now,
  move it, remove it.
- Plays gaplessly with ReplayGain, and tells Navidrome what it played (play counts).
- Saves its queue to Navidrome and loads it at start, paused: a closed player comes back
  where it was. Choices made in it (the tab, the orders, Now playing's tab) are kept in
  `~/.config/music/music.conf`; any choice added later is kept there too.
- An MPRIS player, so the shell's top bar shows it and the shell can pause it, and the
  visualizer changes with its songs.

Not yet: the folder view, release-type shelves, each person's own view (after user
profiles), shuffle and repeat in the bar, playlists on Home, favourites, editing
playlists. Search maybe later: the library should be structured well enough to make it
mostly unneeded.

## The parts

| File | What |
|---|---|
| `main.cpp` | The window on X11 with its `WM_CLASS`, the config, the player, QML |
| `Main.qml` | The pages on a stack above the player bar, the menu, the keys between them, Back, the kept choices, what the menus do |
| `PlayerBar.qml` | What plays and the controls, seeking |
| `LibraryPage.qml`, `Shelf.qml` | The tabs: Home's rows, the grids of covers; Sort |
| `AlbumPage.qml` | An album's or a playlist's tracks, its artist, Play, Shuffle |
| `ArtistPage.qml` | An artist's albums |
| `NowPlayingPage.qml` | What plays; Up next (moving entries) and the lyrics |
| `ActionMenu.qml` | The menu for one thing |
| `CoverArt.qml`, `CoverTile.qml`, `TabButton.qml`, `PlainButton.qml`, `RoundButton.qml`, `PlayerIcon.qml`, `Format.js` | A cover (or a titled tile where there is none), a cover with its title, buttons, drawn icons; times and counts as text |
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

From `../../shared`: `TvShared.App` (`OnScreen`, `ShellClient`, `useX11InGamescope`,
`scaleToScreen`, `quitOnTermination`), `TvShared.Input` (`GamepadInput`, `FreshKeys`,
`HoldOk`) and `TvShared.Ui` (`Theme`, `WrapGrid`).

On the Steam Machine:

```
~/apps/music/
    music               the program
    app.json            manifest for the TV shell
    icon.svg            our amber 7" record icon with a play mark on its label
    lib/                libmpv and what it needs that SteamOS lacks (as Jellyfin's)
~/.config/music/
    navidrome.conf      the server and the TV's user: its password, so it stays there
    music.conf          the choices made in the player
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
Screenshots and the log land in `build/test/<name>/`. `SCREEN=3840x2160` runs it at the TV's
size (scaled 2.0). `test/try.sh down` stops Navidrome.

## The pages

The pages are on a stack (`Main.qml`) above the player bar, which is on every page and holds
all the controls: Now playing has none of its own. Only what can be acted on takes the keys
(Spotify's rule for its TV app); lyrics, titles and covers on their own don't.

**Size.** Sizes in QML are for a screen 1080 pixels high; `main.cpp` sets Qt's scale
factor from the X screen's height before the application exists (`scaleToScreen`, from
`../../shared`): 2.0 on the TV's 4K. The shell writes its sizes for 1440 (1.5 on the TV), so
the player's text and tiles are a third larger than the shell's, which suits a screen looked
at from the sofa for longer. Covers are asked for at the screen's pixels (`CoverArt`: size
times `Screen.devicePixelRatio`); Qt doesn't scale network images itself. Like the shell's,
the factor can't change while the player runs; it follows a new resolution when started
again.

**Between the page and the bar.** Up or Down that the page has no use for goes into the bar:
Down past a page's last row, Up at its top. In the library, Back from inside a tab first
goes up to the tabs, so from anywhere the bar is at most Back and Up away. The bar has two
rows: where it is (a line along its top) and the buttons. Up from the buttons goes to the
line, Up from the line back to the page, where it was. Down from the buttons wraps around to
the page's top (its `enterTop()`: the library's and Now playing's tabs, an album's artist or
Play). So the page and the bar make one loop. Wrapping over the screen edge (Up at a page's
top, Down from the bar's buttons) happens only on a fresh press (`!event.isAutoRepeat`), so
holding a direction stops at the edge instead of looping. Back in the bar goes back to the
page too.
Coming into the library's tabs, from anywhere, lands on the current tab, as in the shell's
top bar. (Qt's `KeyNavigation` sets the reverse link on its target by itself: every tab's
Down to a list or grid made its Up go to whichever tab set it last, so the library's grids
and Home, and Now playing's queue and lyrics, name their Up themselves with
`KeyNavigation.AfterItem`.)

**Seeking:** on the bar's line, Left and Right go back and forward ten seconds a press;
held, thirty after six repeats and sixty after twenty. Never past the track's last second.
OK on the line toggles play/pause.
The line keeps its place and size whether it has the keys or not, with the times at both
ends; with the keys it shows a knob and the times turn white. On Now playing's Lyrics tab,
Down from the tabs goes into the lyrics, to go through them by hand: Up and Down choose a
line; with synced lyrics, OK goes to where it is sung and plays from there if it was paused
(the remote has no play key). Without the keys the lyrics follow the song; taking them
starts at the sung line. A synced line counts as sung 0.2 s before its time: a seek to a
line's start can land a few milliseconds short, which flashed the line before it.

**Holding OK** for 0.6 s opens the menu for what is highlighted (`HoldOk`, the shell's
tiles' gesture); OK let go before that does the usual thing. The menu blocks what is behind
it; only a fresh press of OK chooses in it, so the OK still held from opening it doesn't.
Back closes it. For an album or a playlist before its page is open, its tracks are fetched
first (`Main.qml`, `withTracks`).

- **The library:** the tabs as the shell's top bar has its places: Left and Right move along
  them, OK switches, Down goes in. Home's rows go up and down, each one left and right,
  keeping its place; a row with nothing in it isn't shown. Sort steps through the orders of
  Albums or Compilations, each tab its own.
- **An album or a playlist:** the artist (to their page), Play and Shuffle under the cover,
  the tracks at the right; Right from either the artist or Shuffle goes to the tracks, and
  Left from the tracks goes back to Shuffle. Playing keeps the page: what plays is in the
  bar.
- **Now playing:** opened from the bar (what plays; the lyrics button for Lyrics, the queue
  button for Up next). Its tabs, Up next and Lyrics, like the library's. Up next: OK plays an entry. Moving one (from
  its menu): Up and Down carry it, OK or Back put it down. Synced lyrics keep the sung line
  in the middle; plain ones move along as far through them as the track is through itself.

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

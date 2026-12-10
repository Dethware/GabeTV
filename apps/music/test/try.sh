#!/bin/bash
# Try the music player without the TV: a Navidrome of its own on localhost with a few
# generated tracks, and the built program (../build.sh) under a virtual X server in the build
# image, driven by keys. Everything it makes is in ../build/test/; the test user's password is
# made up on the spot and stays there. The tracks: two albums with covers, a mixtape tagged as
# a compilation, synced lyrics (.lrc) for one track and plain ones (.txt) for another.
#
# Usage: test/try.sh up                  start the test Navidrome (made the first time)
#        test/try.sh down                stop it
#        test/try.sh run <name> <step>…  run the player, then the steps; results in build/test/<name>/
#
# Steps: key:<xdotool key names>  hold:<key> (down for a second)  wait:<seconds>
#        shot:<name> (a screenshot, PNG)
#        mpris (its MPRIS state, appended to mpris.txt)  call:<MPRIS Player method [args]>
# The player's log is app.log. Back on the remote is XF86Back. SCREEN=3840x2160 for the TV's 4K.
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
APP=$(cd -- "$HERE/.." && pwd)
WORK=$APP/build/test
IMAGE=tv/apps/music:test
NAVIDROME=deluan/navidrome:0.65.0
CONTAINER=music-test-navidrome
PORT=4599

tracks() {
    local music=$WORK/music
    [ -d "$music" ] && return
    mkdir -p "$music"
    # tone <file> <Hz> <seconds> <title> <artist> <album> <album artist> <track> <year> [ffmpeg options]
    tone() {
        local f=$1 hz=$2 s=$3 t=$4 a=$5 al=$6 aa=$7 tr=$8 y=$9
        shift 9
        mkdir -p "$music/$(dirname "$f")"
        ffmpeg -loglevel error -y -f lavfi -i "sine=frequency=$hz:duration=$s" -metadata title="$t" \
            -metadata artist="$a" -metadata album="$al" -metadata album_artist="$aa" \
            -metadata track="$tr" -metadata date="$y" "$@" "$music/$f"
    }
    tone "Test Artist/First Album/01 Opening.mp3" 440 20 "Opening" "Test Artist" "First Album" "Test Artist" 1 2001
    tone "Test Artist/First Album/02 Middle.flac" 523 20 "Middle" "Test Artist" "First Album" "Test Artist" 2 2001
    tone "Test Artist/First Album/03 Closing.ogg" 659 20 "Closing" "Test Artist" "First Album" "Test Artist" 3 2001
    tone "Test Artist/Second Album/01 Again.mp3" 330 15 "Again" "Test Artist" "Second Album" "Test Artist" 1 2005
    tone "Test Artist/Second Album/02 More.mp3" 392 15 "More" "Test Artist" "Second Album" "Test Artist" 2 2005
    tone "jwz/jwz mixtape 001/01 Someone.mp3" 600 12 "Someone (1994)" "Some Band" "jwz mixtape 001" "jwz" 1 2010 -metadata compilation=1
    tone "jwz/jwz mixtape 001/02 Other.mp3" 700 12 "Other (1999)" "Other Band" "jwz mixtape 001" "jwz" 2 2010 -metadata compilation=1
    ffmpeg -loglevel error -y -f lavfi -i "color=c=0x2e7d32:s=600x600" -frames:v 1 "$music/Test Artist/First Album/cover.jpg"
    ffmpeg -loglevel error -y -f lavfi -i "color=c=0x6a1b9a:s=600x600" -frames:v 1 "$music/Test Artist/Second Album/cover.jpg"
    printf '%s\n' '[00:00.00]First line of the opening' '[00:04.00]Second line, four seconds in' \
        '[00:08.00]Third line, eight seconds in' '[00:12.00]Fourth line' '[00:16.00]Last line' \
        > "$music/Test Artist/First Album/01 Opening.lrc"
}

# Plain lyrics, without times, beside the second track; also into a test library made before.
plain_lyrics() {
    local file="$WORK/music/Test Artist/First Album/02 Middle.txt"
    [ -f "$file" ] && return
    printf '%s\n' 'A plain line, no time' 'Another plain line' 'A third one' 'A fourth one' 'A fifth one' \
        'A sixth one' 'A seventh one' 'The last plain line' > "$file"
}

up() {
    tracks
    plain_lyrics
    mkdir -p "$WORK/data" "$WORK/config/music"
    docker rm -f "$CONTAINER" >/dev/null 2>&1 || true
    docker run -d --name "$CONTAINER" -u "$(id -u):$(id -g)" -p "127.0.0.1:$PORT:4533" \
        -e ND_PLUGINS_ENABLED=false -e ND_SCANNER_SCHEDULE=0 \
        -v "$WORK/music:/music:ro" -v "$WORK/data:/data" "$NAVIDROME" >/dev/null
    for _ in $(seq 30); do curl -sf "http://127.0.0.1:$PORT/ping" >/dev/null && break; sleep 1; done
    local conf=$WORK/config/music/navidrome.conf
    if [ ! -f "$conf" ]; then
        local password
        password=$(head -c 30 /dev/urandom | base64 | tr -dc 'A-Za-z0-9' | head -c 20)
        curl -sf -X POST -H 'Content-Type: application/json' \
            -d "{\"username\":\"tvtest\",\"password\":\"$password\"}" "http://127.0.0.1:$PORT/auth/createAdmin" >/dev/null
        (umask 077; printf '[navidrome]\nurl=http://127.0.0.1:%s\nuser=tvtest\npassword=%s\n' "$PORT" "$password" > "$conf")
        sleep 3   # the first scan
    fi
    echo "test Navidrome on http://127.0.0.1:$PORT"
}

image() {
    docker image inspect "$IMAGE" >/dev/null 2>&1 && return
    printf 'FROM tv/apps/music:dev\nRUN pacman -S --noconfirm --needed xorg-server-xvfb xdotool && pacman -Scc --noconfirm\n' \
        | docker build -q -t "$IMAGE" - >/dev/null
}

run() {
    local name=$1
    shift
    [ -x "$APP/build/music/music" ] || { echo "build it first: ./build.sh" >&2; exit 1; }
    image
    local out=$WORK/$name
    rm -rf "$out"
    mkdir -p "$out"
    # D-Bus wants the user to exist.
    printf 'root:x:0:0::/root:/bin/sh\ntester:x:%s:%s::/tmp:/bin/sh\n' "$(id -u)" "$(id -g)" > "$WORK/passwd"
    printf 'root:x:0:\ntester:x:%s:\n' "$(id -g)" > "$WORK/group"
    docker run --rm --network host -u "$(id -u):$(id -g)" -e HOME=/tmp -e XDG_CONFIG_HOME=/cfg \
        -e MUSIC_AUDIO_OUTPUT=null -e QT_QPA_PLATFORM=xcb -e QT_FORCE_STDERR_LOGGING=1 -e SCREEN="${SCREEN:-1920x1080}" \
        -v "$APP/build/music:/app:ro" -v "$WORK/config:/cfg" -v "$HERE/drive.sh:/drive.sh:ro" \
        -v "$WORK/passwd:/etc/passwd:ro" -v "$WORK/group:/etc/group:ro" -v "$out:/out" \
        "$IMAGE" dbus-run-session -- /drive.sh "$@"
    tail -n 1 "$out/app.log"
}

case "${1:-}" in
    up) up ;;
    down) docker rm -f "$CONTAINER" >/dev/null && echo stopped ;;
    run) shift; run "$@" ;;
    *) sed -n '2,16p' "$0" >&2; exit 2 ;;
esac

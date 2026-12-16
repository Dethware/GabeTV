#!/bin/bash
# Copy the built music player (./build.sh) to the Steam Machine and install the user service
# the TV shell starts it with. A running player is restarted, so it runs the new files.
#
# Usage: ./deploy.sh
#        ./deploy.sh --log    follow its log
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
TARGET=${TARGET:-deck@gabecube}
# Where it lives on the Steam Machine, relative to the home directory.
FOLDER=${FOLDER:-apps/music}

if [ "${1:-}" = --log ]; then
    exec ssh "$TARGET" journalctl --user -u music.service -f -o cat
fi

[ -x "$HERE/build/music/music" ] || { echo "build it first: ./build.sh" >&2; exit 1; }

ssh "$TARGET" "mkdir -p '$FOLDER'"
rsync -a --delete --exclude /app.json --exclude '/icon.*' "$HERE/build/music/" "$TARGET:$FOLDER/"
rsync -a "$HERE/app.json" "$HERE/icon.svg" "$TARGET:$FOLDER/"
ssh "$TARGET" "
    # The program's own search path (lib/) also finds what libmpv needs: only it is checked.
    missing=\$(ldd '$FOLDER/music' | grep 'not found' | sort -u)
    if [ -n \"\$missing\" ]; then
        echo 'missing libraries:' >&2
        echo \"\$missing\" >&2
        exit 1
    fi
    [ -f .config/music/navidrome.conf ] || echo 'no ~/.config/music/navidrome.conf yet (README.md, Setup)' >&2
"

# Installed, not enabled: the shell starts it from its tile. A running one restarts.
rsync -a "$HERE/music.service" "$TARGET:.config/systemd/user/"
ssh "$TARGET" '
    systemctl --user daemon-reload
    if systemctl --user is-active --quiet music.service; then
        systemctl --user restart music.service && echo "restarted music.service"
    fi
    echo "installed"
'

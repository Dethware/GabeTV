#!/bin/bash
# Copy the built OpenTitus binary (./build.sh), its manifest, icon and game data to the
# Steam Machine, check its libraries, and install the user service the TV shell starts it with.
# Settings and saves (settings.json, titus.json, moktar.json, states/) on the Steam Machine
# are left alone.
#
# Usage: ./deploy.sh
#        ./deploy.sh --log    follow its log
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
TARGET=${TARGET:-deck@gabecube}
# Where it lives on the Steam Machine, relative to the home directory.
FOLDER=${FOLDER:-apps/opentitus}
# Local folder containing the proprietary TITUS/ and/or MOKTAR/ game data folders.
DATA_DIR=${DATA_DIR:-$HOME/bin/OpenTitus}

if [ "${1:-}" = --log ]; then
    exec ssh "$TARGET" journalctl --user -u opentitus.service -f -o cat
fi

[ -x "$HERE/build/opentitus/opentitus" ] || { echo "build it first: ./build.sh" >&2; exit 1; }

ssh "$TARGET" "mkdir -p '$FOLDER'"
rsync -a --delete \
    --exclude /TITUS \
    --exclude /MOKTAR \
    --exclude /settings.json \
    --exclude /titus.json \
    --exclude /moktar.json \
    --exclude /states \
    --exclude /app.json \
    --exclude '/icon.*' \
    "$HERE/build/opentitus/" "$TARGET:$FOLDER/"
rsync -a "$HERE/app.json" "$HERE/icon.jpg" "$TARGET:$FOLDER/"

# Copy proprietary game data if present in DATA_DIR (never stored in this repository).
for game in TITUS MOKTAR; do
    if [ -d "$DATA_DIR/$game" ]; then
        rsync -a "$DATA_DIR/$game/" "$TARGET:$FOLDER/$game/"
    fi
done

ssh "$TARGET" "
    missing=\$(ldd '$FOLDER/opentitus' | grep 'not found' | sort -u)
    if [ -n \"\$missing\" ]; then
        echo 'missing libraries:' >&2
        echo \"\$missing\" >&2
        exit 1
    fi
    if [ ! -d '$FOLDER/TITUS' ] && [ ! -d '$FOLDER/MOKTAR' ]; then
        echo 'warning: no TITUS/ or MOKTAR/ game data in ~/$FOLDER (set DATA_DIR and re-run)' >&2
    fi
    echo \"installed \$(cat '$FOLDER/VERSION') in ~/$FOLDER, all libraries found\"
"

# The service is only installed, not enabled or started: the shell starts it from its tile.
# A parked game keeps running; it gets the new binary the next time it starts.
rsync -a "$HERE/opentitus.service" "$TARGET:.config/systemd/user/"
ssh "$TARGET" 'systemctl --user daemon-reload'
echo "service installed"

#!/bin/bash
# Copy the built visualizer (./build.sh) to the Steam Machine with the preset and texture
# packs, and install the user service the TV shell starts it with. A running visualizer is
# restarted, so it runs the new files.
#
# Usage: ./deploy.sh
#        ./deploy.sh --log    follow its log
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
TARGET=${TARGET:-deck@gabecube}
# Where it lives on the Steam Machine, relative to the home directory.
FOLDER=${FOLDER:-apps/visualizer}
# The packs, at pinned commits of https://github.com/projectM-visualizer/. Not kept in this
# repository: their presets were released under no licence (the log, "A music visualizer").
PRESETS_COMMIT=${PRESETS_COMMIT:-0180df21f5e0bd39b9060cc5de420ed2f1f9e509}  # presets-cream-of-the-crop
TEXTURES_COMMIT=${TEXTURES_COMMIT:-6368812f27bc747b517218fbf89d21d59afce4d9} # presets-milkdrop-texture-pack

if [ "${1:-}" = --log ]; then
    exec ssh "$TARGET" journalctl --user -u visualizer.service -f -o cat
fi

[ -x "$HERE/build/visualizer/visualizer" ] || { echo "build it first: ./build.sh" >&2; exit 1; }

# fetch <repository> <commit> <folder>: a pack at its commit, once.
fetch() {
    local dir=$HERE/build/packs/$3
    if [ ! -d "$dir/.git" ]; then
        git init --quiet "$dir"
        git -C "$dir" fetch --quiet --depth 1 "https://github.com/projectM-visualizer/$1.git" "$2"
        git -C "$dir" checkout --quiet FETCH_HEAD
    elif [ "$(git -C "$dir" rev-parse HEAD)" != "$2" ]; then
        echo "build/packs/$3 is not at $2: remove it to fetch that commit" >&2
        exit 1
    fi
}
fetch presets-cream-of-the-crop "$PRESETS_COMMIT" cream-of-the-crop
fetch presets-milkdrop-texture-pack "$TEXTURES_COMMIT" textures

ssh "$TARGET" "mkdir -p '$FOLDER/presets' '$FOLDER/textures'"
rsync -a --delete --exclude presets --exclude textures --exclude /app.json --exclude '/icon.*' "$HERE/build/visualizer/" "$TARGET:$FOLDER/"
rsync -a "$HERE/app.json" "$HERE/icon.jpg" "$TARGET:$FOLDER/"
rsync -a --delete --exclude .git "$HERE/build/packs/cream-of-the-crop/" "$TARGET:$FOLDER/presets/cream-of-the-crop/"
rsync -a --delete --exclude .git "$HERE/build/packs/textures/textures/" "$TARGET:$FOLDER/textures/"
ssh "$TARGET" "
    missing=\$(ldd '$FOLDER/visualizer' | grep 'not found' | sort -u)
    if [ -n \"\$missing\" ]; then
        echo 'missing libraries:' >&2
        echo \"\$missing\" >&2
        exit 1
    fi
"

# Installed, not enabled: the shell starts it from its tile. A running one restarts.
rsync -a "$HERE/visualizer.service" "$TARGET:.config/systemd/user/"
ssh "$TARGET" '
    systemctl --user daemon-reload
    if systemctl --user is-active --quiet visualizer.service; then
        systemctl --user restart visualizer.service && echo "restarted visualizer.service"
    fi
    echo "installed"
'

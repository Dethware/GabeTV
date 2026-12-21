#!/bin/bash
# Copy the built assistant and its models to the Steam Machine and restart its service. No
# root needed. The first time copies about 600 MB.
#
# Usage: ./deploy.sh          deploy and restart
#        ./deploy.sh --log    follow its log
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
TARGET=${TARGET:-deck@gabecube}
# The saved recordings are next to it, in .local/share/assistant/recordings.
DIR=.local/share/assistant/program

if [ "${1:-}" = --log ]; then
    exec ssh "$TARGET" journalctl --user -u assistant.service -f -o cat
fi

[ -x "$HERE/build/program/assistant" ] || { echo "build it first: ./build.sh" >&2; exit 1; }

ssh "$TARGET" "mkdir -p $DIR .config/systemd/user"
rsync -a --delete "$HERE/build/program/assistant" "$HERE/build/program/lib" "$HERE/build/models" "$TARGET:$DIR/"
rsync -a "$HERE/assistant.service" "$TARGET:.config/systemd/user/"
ssh "$TARGET" "
    missing=\$(ldd $DIR/assistant | grep 'not found' | sort -u)
    if [ -n \"\$missing\" ]; then
        echo \"missing libraries: \$missing\" >&2
        exit 1
    fi
    systemctl --user daemon-reload && systemctl --user enable assistant.service \
        && systemctl --user restart assistant.service && sleep 1 \
        && systemctl --user --no-pager status assistant.service | head -5"

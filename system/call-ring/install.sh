#!/bin/bash
# Install the call-ring listener on the Steam Machine as a user service and start it.
#
# Usage: ./install.sh            install, enable and (re)start
#        ./install.sh --remove   stop, disable and remove it
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
TARGET=${TARGET:-deck@gabecube}

if [ "${1:-}" = --remove ]; then
    ssh "$TARGET" 'systemctl --user disable --now call-ring.service; rm -rf .local/share/call-ring .config/systemd/user/call-ring.service; systemctl --user daemon-reload'
    exit
fi

ssh "$TARGET" 'mkdir -p .local/share/call-ring .config/systemd/user'
rsync -a "$HERE/call-ring.py" "$TARGET:.local/share/call-ring/"
rsync -a "$HERE/call-ring.service" "$TARGET:.config/systemd/user/"
ssh "$TARGET" 'systemctl --user daemon-reload && systemctl --user enable call-ring.service && systemctl --user restart call-ring.service && sleep 2 && systemctl --user --no-pager status call-ring.service | head -n 6'

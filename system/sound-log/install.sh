#!/bin/bash
# Install the sound log on the Steam Machine as a user service and start it. No root needed.
#
# Usage: ./install.sh            install, enable and (re)start
#        ./install.sh --now      write everything down now, and show it
#        ./install.sh --log      show what it wrote so far
#        ./install.sh --remove   stop, disable and remove it, with its pictures
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
TARGET=${TARGET:-deck@gabecube}

case "${1:-}" in
--remove)
    ssh "$TARGET" 'systemctl --user disable --now sound-log.service; rm -rf .local/share/sound-log .config/systemd/user/sound-log.service; systemctl --user daemon-reload'
    exit
    ;;
--now)
    exec ssh "$TARGET" 'systemctl --user kill -s USR1 sound-log.service && sleep 6 && journalctl --user -u sound-log.service --no-pager -o short-precise --since "-5 min"'
    ;;
--log)
    exec ssh "$TARGET" journalctl --user -u sound-log.service --no-pager -o short-precise
    ;;
esac

ssh "$TARGET" 'mkdir -p .local/share/sound-log .config/systemd/user'
rsync -a "$HERE/sound-log.py" "$TARGET:.local/share/sound-log/"
rsync -a "$HERE/sound-log.service" "$TARGET:.config/systemd/user/"
ssh "$TARGET" 'systemctl --user daemon-reload && systemctl --user enable sound-log.service && systemctl --user restart sound-log.service && sleep 2 && systemctl --user --no-pager status sound-log.service | head -n 6'

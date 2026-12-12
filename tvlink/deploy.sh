#!/bin/bash
# Copy the built service to the Steam Machine and restart it. No root needed, once the
# cable is set up (see --system).
#
# Usage: ./deploy.sh            deploy and restart
#        ./deploy.sh --log      follow its log
#        ./deploy.sh --system   print the command that sets up the cable (needs sudo)
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
TARGET=${TARGET:-deck@gabecube}
DIR=.local/share/tvlink

system_command() {
    echo "ssh -t $TARGET sudo bash $DIR/system/install.sh"
}

case "${1:-}" in
--log)
    exec ssh "$TARGET" journalctl --user -u tvlink.service -f -o cat
    ;;
--system)
    system_command
    exit
    ;;
esac

ssh "$TARGET" "mkdir -p $DIR .config/systemd/user"
rsync -a "$HERE/build/tvlink" "$TARGET:$DIR/"
rsync -a --delete "$HERE/system/" "$TARGET:$DIR/system/"
rsync -a "$HERE/tvlink.service" "$TARGET:.config/systemd/user/"
ssh "$TARGET" 'systemctl --user daemon-reload && systemctl --user enable tvlink.service \
    && systemctl --user restart tvlink.service && sleep 1 \
    && systemctl --user --no-pager status tvlink.service | head -5'

if ! ssh "$TARGET" "cmp -s $DIR/system/tv-link.network /etc/systemd/network/50-tv-link.network \
    && cmp -s $DIR/system/tv-link-nm.conf /etc/NetworkManager/conf.d/50-tv-link.conf \
    && cmp -s $DIR/system/tv-link-zone.xml /etc/firewalld/zones/tv-link.xml \
    && cmp -s $DIR/system/tv-link-keep.conf /etc/atomic-update.conf.d/tvlink.conf"; then
    echo "The cable isn't set up with this version. To set it up:" >&2
    echo "    $(system_command)" >&2
fi

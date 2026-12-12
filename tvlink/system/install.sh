#!/bin/bash
# The part of the TV link that needs root, run on the Steam Machine itself:
#
#   sudo bash ~/.local/share/tvlink/system/install.sh            set up or update the cable
#   sudo bash ~/.local/share/tvlink/system/install.sh --remove   give the port back to NetworkManager
#
# It hands the Ethernet port with the cable to the TV from NetworkManager to systemd-networkd,
# which gives the port a fixed address and the TV its own one (tv-link.network), lets the
# TV's request for that address through the firewall (tv-link-zone.xml), and keeps these
# settings across SteamOS updates. The tvlink service itself is a user unit and needs
# none of this to be installed.
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
NETWORK=/etc/systemd/network/50-tv-link.network
NM_CONF=/etc/NetworkManager/conf.d/50-tv-link.conf
ZONE=/etc/firewalld/zones/tv-link.xml
KEEP=/etc/atomic-update.conf.d/tvlink.conf

if [ "$(id -u)" != 0 ]; then
    echo "run this with sudo" >&2
    exit 1
fi

if [ "${1:-}" = --remove ]; then
    rm -f "$NETWORK" "$NM_CONF" "$ZONE" "$KEEP"
    firewall-cmd --reload >/dev/null
    systemctl disable --now systemd-networkd.service systemd-networkd.socket \
        systemd-networkd-varlink.socket systemd-networkd-varlink-metrics.socket \
        systemd-networkd-resolve-hook.socket 2>/dev/null || true
    systemctl reload NetworkManager
    echo "removed; NetworkManager has the port again"
    exit
fi

# The NetworkManager profile made by hand while exploring the cable goes; the port is
# networkd's from now on.
if nmcli -t -f NAME connection show | grep -qx tv-link; then
    nmcli connection delete tv-link
fi
install -D -m 0644 "$HERE/tv-link.network" "$NETWORK"
install -D -m 0644 "$HERE/tv-link-nm.conf" "$NM_CONF"
install -D -m 0644 "$HERE/tv-link-zone.xml" "$ZONE"
install -D -m 0644 "$HERE/tv-link-keep.conf" "$KEEP"
systemctl reload NetworkManager
firewall-cmd --reload >/dev/null
systemctl enable --now systemd-networkd.service
# Enabling networkd also enables its wait for the network at boot. The cable is never
# "online" (no route out, the TV may be off), and NetworkManager already answers for the
# machine's network, so that wait would only hold the boot up.
systemctl disable systemd-networkd-wait-online.service
networkctl reload
networkctl status enp5s0 --no-pager | head -n 12

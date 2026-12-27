#!/bin/bash
# Wake the Steam Machine (gabecube) over Wi-Fi with a Wake-on-WLAN magic packet,
# then wait until SSH is reachable.
#
# Usage: ./system/wake-machine.sh [--no-wait]
#
# Environment overrides:
#   MAC       target MAC address (default: b8:d0:8f:b6:63:3f)
#   BROADCAST UDP broadcast address (default: 10.13.37.255)
#   PORT      UDP port (default: 9)
#   HOST      hostname or IP to check for SSH (default: gabecube)
#   WAIT      seconds to wait for SSH (default: 20)
set -euo pipefail

MAC=${MAC:-b8:d0:8f:b6:63:3f}
BROADCAST=${BROADCAST:-10.13.37.255}
PORT=${PORT:-9}
HOST=${HOST:-gabecube}
WAIT=${WAIT:-20}
NO_WAIT=0

case "${1:-}" in
-h | --help)
    sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
    ;;
--no-wait)
    NO_WAIT=1
    ;;
"") ;;
*)
    echo "Usage: $0 [--no-wait]" >&2
    exit 2
    ;;
esac

ssh_ready() {
    python3 - "$HOST" <<'PY'
import socket, sys
try:
    with socket.create_connection((sys.argv[1], 22), timeout=1):
        pass
except OSError:
    sys.exit(1)
PY
}

if [ "$NO_WAIT" -eq 0 ] && ssh_ready; then
    echo "$HOST is already awake"
    exit 0
fi

python3 - "$MAC" "$BROADCAST" "$PORT" <<'PY'
import socket, sys
mac = bytes.fromhex(sys.argv[1].replace(":", "").replace("-", ""))
if len(mac) != 6:
    sys.exit(f"invalid MAC address: {sys.argv[1]}")
pkt = b"\xff" * 6 + mac * 16
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.sendto(pkt, (sys.argv[2], int(sys.argv[3])))
PY

echo "Sent Wake-on-WLAN magic packet to $MAC via $BROADCAST:$PORT"
[ "$NO_WAIT" -eq 1 ] && exit 0

for ((i = 1; i <= WAIT; i++)); do
    if ssh_ready; then
        echo "$HOST is awake (SSH ready after ${i}s)"
        exit 0
    fi
    sleep 1
done

echo "$HOST did not come up within ${WAIT}s" >&2
exit 1

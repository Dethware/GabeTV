# TV link: development

`tvlink` is the only program that talks to the LG TV (OLED55G64LW, webOS) over the network.
The findings behind it, including what doesn't work and why, are in the log,
`docs/gabecube-findings.md`, under "A cable from the TV to the machine's Ethernet port".

## The layers

| Layer | Who | Through |
|---|---|---|
| The cable: addresses, no route out | systemd-networkd | `system/tv-link.network` |
| NetworkManager keeps off that port | NetworkManager | `system/tv-link-nm.conf` |
| The TV may ask for its address, nothing more | firewalld | `system/tv-link-zone.xml` |
| Turning the TV on | `WakeOnLan` | UDP broadcast on the cable |
| The TV's control interface | `Ssap` | WebSocket, wss on 3001 |
| The remote's buttons | `ButtonSocket` | a second WebSocket from `Ssap` |
| What the machine sees | `TvService` | session D-Bus, `local.tvlink` |
| From a shell | `Client` (`tvlink <command>`) | the same D-Bus |

## The cable

The TV must never reach the internet, so the cable is a network of two with nothing on
either side: no gateway, no DNS handed out, no forwarding on the machine.

NetworkManager owns the machine's network, but it hands out addresses only in its
"shared" mode, which also routes and masquerades the other side out through the machine.
So the port with the cable is systemd-networkd's instead (`tv-link-nm.conf` tells
NetworkManager to leave it alone). networkd is on stock SteamOS, switched off; the
files it ships match only container and VM interfaces, so enabling it touches nothing else.
`tv-link.network` gives the port 192.168.77.1/24 and runs networkd's DHCP server with one
address to offer, 192.168.77.2, so the TV's address is fixed without naming its hardware.
Link-local addresses are off, which also keeps NetworkManager's multicast route
(224.0.0.0/4 through the cable, seen while exploring with link-local) from coming back.

SteamOS runs firewalld. Left to itself, the port falls into its default zone, "public",
which lets in ports 1024 and up but drops DHCP's port 67, so the TV's requests for an
address never reached networkd. `tv-link-zone.xml` gives the port a zone of its own that
lets in DHCP and nothing else; tvlink's connections to the TV are answers to what the
machine started, which any zone lets back in.

All three files are in `/etc`; `tv-link-keep.conf` adds them to the update keep list. networkd's
enable links are kept by SteamOS's own list.

## The TV's interface

`Ssap` keeps one WebSocket to the TV, registered with the client key from pairing, and
reconnects whenever it drops (the TV in standby, the TV's own restart, the cable): every two
seconds for the first twenty, then every half minute. A pulled cable doesn't end a TCP
connection by itself, so it pings every ten seconds and drops one that hasn't answered for
25. Requests carry an id and are answered by it; subscriptions push the current value and
every change, and are sent again after each reconnect. `TvService` subscribes to the power
state, the volume and the app in front, and turns them into its D-Bus properties: the
properties say what the TV reports, not what was last asked of it.

The TV certificate isn't checked: it is the TV's own, self-signed. The cable is what makes
the other end the TV.

`WakeOnLan` needs the TV's hardware address, which a TV in standby can't be asked for. The
service reads it from the machine's neighbour table each time it connects and keeps it in
`~/.config/tvlink/tv-hardware-address`.

The pairing is unsigned (`Registration.h` says why), which gives reads but not writes to
the TV's settings. Writes go through an alert whose onclose is the settings call
(`Ssap::luna`): invisible when the alert has only onclose, one key per call.

The key is a secret of this machine: it lives in `~/.config/tvlink/client-key` and is never
logged or committed.

## Planned next

1. The shell: the screen off and on through `SetScreen` instead of HDMI-CEC standby, which
   drops the HDMI link; the volume as the TV reports it.

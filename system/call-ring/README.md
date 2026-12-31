# call-ring

A user service that keeps an outbound WebSocket connection to `call.peterix.cz` (`listen`
role) so incoming video calls can wake the TV and open the Call app — both while the
machine is already in use and right after a Wake-on-WLAN resume from sleep.

When `wake-ring` arrives, it calls `local.tvshell.OpenApp("call")` over the session bus.
`tvshell` turns on the screen and TV, opens the Call app, and returns the TV to sleep after
two minutes idle if nobody answers.

## Install

```bash
./install.sh
```

Remove with `./install.sh --remove`.

## Configuration

Defaults work out of the box (`wss://call.peterix.cz/ws`, peer `sweden`, app `call`).
Optional overrides go in `~/.config/tvshell/call-ring.conf`:

```ini
url=wss://call.peterix.cz/ws
id=sweden
app=call
```

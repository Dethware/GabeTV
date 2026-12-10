# Steam interface watchdog

Steam's Gaming Mode interface sometimes hangs when its side menu opens or closes: the
screen freezes, partly blurred, and takes no input until Steam notices and restarts its
interface, one to five minutes later. This small service keeps that from happening, and
ends a hang that gets through anyway.

It happens when the menu opens while a program Steam didn't start is on screen or loaded
as if it were a game. The TV's home screen and the apps it shows are such programs, so with
them it happens often. The watchdog works without the TV as well.

The same menu can also break SteamOS's CEC service, which talks to the TV over HDMI: opened
and closed quickly many times, it can leave the service without its connection to the TV,
and then the TV stops waking up, going to standby and changing volume until the service
restarts. The watchdog notices that within about 20 seconds and restarts the service.

## Install

    ./install.sh             # copy it to the Steam Machine, enable and start it (no root)
    ./install.sh --log       # what it has done so far
    ./install.sh --remove    # stop and remove it

It runs as the user service `steam-ui-watchdog.service`, started with every Gaming Mode
session. Another machine: `TARGET=user@host ./install.sh`.

## What to expect

- Where the menu would have hung, it appears a moment late instead, after a short stutter
  of up to about a second. The journal gets a line for each time (`./install.sh --log`).
- If one gets through anyway, Steam's interface comes back about 15 seconds later instead of
  minutes: the watchdog ends the stuck process, and Steam starts a new one at once. That
  also gets a line in the journal.
- At boot it may start before Steam's display is there. It then waits for the display and
  says so in the journal ("waiting for X display :0"), followed by "watching for focus
  fights" once it is up. Until then only the second layer (ending a hang) works.
- A false alarm would look like Steam's interface reloading for a few seconds while you were
  using it. If that happens without a hang, the log line says when; raise `--hang-seconds`
  in the service file's `ExecStart`.
- Ending the process outright means Steam's own crash report for the hang isn't produced.
- After a hang that had to be ended, Steam may stay slow, its interface drawn without the
  graphics card, until "Restart Steam" in its power menu. That also happens when Steam ends
  the hang itself.
- `--no-fights` in the service file's `ExecStart` turns the first part off and leaves only
  the 15-second rescue.
- When the CEC service has lost the TV, a TV command in those 20 seconds may not arrive.
  The journal says when the service was restarted. `--no-cecd` leaves the service alone.

How a hang is recognised and stopped, and the measurements behind the numbers, are in the
script's header and in `docs/gabecube-findings.md`.

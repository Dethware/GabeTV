# TV link

The part of the TV setup that talks to the LG TV over a network cable of its own, from the
Steam Machine's Ethernet port to the TV's. Over it the machine can turn the TV on and off,
switch the picture off and on without the TV losing the machine's signal, read and set the
volume, switch inputs, press the remote's buttons, read and change the TV's settings, and
show a message on the TV.

The TV never gets the internet this way: the cable joins the TV and the machine and
nothing else. The TV gets an address from the machine, but no way out.

## What you need

- A cable from the machine's Ethernet port to the TV's. The machine keeps using Wi-Fi for
  everything else.
- On the TV, its "Turn on via Wi-Fi" setting switched on (it covers the cable too), so the
  machine can turn the TV on.

## Install

On your computer, in this folder:

    ./build.sh
    ./deploy.sh

The first time, `deploy.sh` prints a command that sets up the cable; run it once (it asks
for the machine's sudo password). It gives the machine's Ethernet port the address
192.168.77.1 and the TV 192.168.77.2, and keeps that across SteamOS updates.

Then pair it, once:

    ssh deck@gabecube .local/share/tvlink/tvlink pair

The TV shows a prompt; accept it with the TV's remote. The key the TV gives is kept in
`~/.config/tvlink/` on the machine.

## Use

On the machine (over ssh), `~/.local/share/tvlink/tvlink help` lists the commands. Shown
here as `tvlink`:

    tvlink status                       what the TV is doing: on, screen off, standby; volume; input
    tvlink on | off
    tvlink screen off | on              the picture only; the TV stays on
    tvlink volume 20 | mute on | input HDMI_3 | button HOME | toast "Hello"
    tvlink settings picture backlight pictureMode
    tvlink set picture backlight 28

## Remove

    ssh -t deck@gabecube sudo bash .local/share/tvlink/system/install.sh --remove

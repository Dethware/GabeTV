# Sound log

Writes down what happens to the sound between the Steam Machine, the TV and the soundbar.
Sometimes, after the TV wakes, it loses the soundbar: its menu still says HDMI ARC, but its
own speakers play. This records every wake of the TV, and more while the soundbar is gone,
so the bad wakes can be compared with the good ones.

It changes nothing. When the soundbar has been gone for 12 seconds with the TV on, the TV
shows "The soundbar dropped off. Writing it down." It needs the TV link
([tvlink](../../tvlink/README.md)) for the TV's side.

## Install

    ./install.sh             # copy it to the Steam Machine, enable and start it (no root)
    ./install.sh --now       # write everything down now, and show the last five minutes
    ./install.sh --log       # everything so far
    ./install.sh --remove    # stop and remove it, with its pictures

It runs as the user service `sound-log.service`. Another machine: `TARGET=user@host ./install.sh`.

When something is wrong with the sound, or the TV shows a dialog of its own, run
`./install.sh --now` before touching anything. It also saves a picture of the TV's screen on
the Steam Machine, in `~/.local/share/sound-log/screens`.

## Reading it

    --- the TV is on
    state (wake +0 s): output: external_arc_sound_mode_sync at 17; soundbar: HDMI_2 LG NS90TY, …
    cec: AudioLogicalAddress 0
    SOUNDBAR MISSING: the TV is on and the soundbar has been gone for 12 s
    soundbar back after 470 s

- `cec:` and `tv:` lines are changes as they happen. `AudioLogicalAddress` is 5 with the
  soundbar there and 0 without it.
- `cec 5→all: …` is a message on HDMI-CEC: 0 is the TV, 4 the Steam Machine, 5 the soundbar.
  Only messages to everyone or to the machine can be seen, not what the TV and the soundbar
  say to each other.
- `state` lines are what each side says at that moment: `output` is where the TV says it
  plays, `settings` what its menu is set to, `soundbar` whether the TV sees it, `formats` the
  sound formats the TV gives the machine, `playing` whether the machine is sending sound.
- `cec power` and `cec system audio` are the soundbar's own answers, asked for with `--now`
  and once it has been missing for 30 seconds. The LG NS90TY doesn't answer either while
  everything works, so `A timeout occurred` there is normal; another error isn't.

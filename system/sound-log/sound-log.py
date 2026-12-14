#!/usr/bin/env python3
"""Writes down what happens to the sound between the machine, the TV and the soundbar.

Sometimes, after the TV wakes, it loses the soundbar: its menu still says HDMI ARC, but its
own speakers play. It can't be brought about at will, so this records every wake, the good
ones to compare with, and more while the soundbar is gone. To the journal:

- as they come: changes of the TV's power and app (tvlink), of the soundbar's and the
  machine's CEC addresses (cecd), and the CEC messages cecd passes on;
- "state" lines, at set times after each wake and for as long as the soundbar is missing:
  what the TV says its sound output is, whether it sees the soundbar, the audio formats it
  gives the machine, and whether the machine is playing;
- "SOUNDBAR MISSING" when the TV is on without it, with a message on the TV, and "soundbar
  back" when it returns.

SIGUSR1 (./install.sh --now) writes everything at once, with a picture of the TV's screen.

It listens on CEC and sends nothing there by itself until the soundbar has been missing for
ASK_AFTER seconds: questions during the wake could disturb the very thing it watches.
"""

import glob
import json
import os
import re
import signal
import ssl
import sys
import threading
import time
import urllib.request

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

CEC = ("com.steampowered.CecDaemon1", "/com/steampowered/CecDaemon1/Devices/Cec0",
       "com.steampowered.CecDaemon1.CecDevice1")
TV = ("local.tvlink", "/local/tvlink", "local.tvlink")
PROPERTIES = "org.freedesktop.DBus.Properties"

# Seconds after a wake at which to write the state. The soundbar is normally back 6 to 9 s
# after the picture, about when tvlink reaches the TV.
WAKE_TIMES = (0, 3, 6, 10, 15, 20, 30, 45, 60, 120, 300)
# How long the TV may be on without the soundbar before it counts as missing.
GRACE = 12
# While it is missing: every 10 s for the first two minutes, then every minute.
MISSING_STEP, MISSING_SLOW_STEP, MISSING_SLOW_AFTER = 10, 60, 120
# Missing for this long: ask the soundbar over CEC too.
ASK_AFTER = 30

SOUNDBAR = 5
OPCODES = {
    0x00: "Feature Abort", 0x36: "Standby", 0x70: "System Audio Mode Request", 0x71: "Give Audio Status",
    0x72: "Set System Audio Mode", 0x7A: "Report Audio Status", 0x7D: "Give System Audio Mode Status",
    0x7E: "System Audio Mode Status", 0x80: "Routing Change", 0x81: "Routing Information",
    0x82: "Active Source", 0x84: "Report Physical Address", 0x85: "Request Active Source",
    0x86: "Set Stream Path", 0x87: "Device Vendor ID", 0x8F: "Give Device Power Status",
    0x90: "Report Power Status", 0xA3: "Report Short Audio Descriptor",
    0xA4: "Request Short Audio Descriptor", 0xC0: "Initiate ARC", 0xC1: "Report ARC Initiated",
    0xC2: "Report ARC Terminated", 0xC3: "Request ARC Initiation", 0xC4: "Request ARC Termination",
    0xC5: "Terminate ARC",
}
SCREENS = os.path.expanduser("~/.local/share/sound-log/screens")


def say(text):
    print(text, flush=True)


def describe_message(data):
    if not data:
        return "poll"
    return "%s [%s]" % (OPCODES.get(data[0], "opcode 0x%02x" % data[0]), " ".join("%02x" % byte for byte in data))


def read(path):
    try:
        with open(path) as file:
            return file.read()
    except OSError:
        return ""


def machine_state():
    """The audio formats the TV gives the machine, and whether the HDMI sound is running."""
    formats = "none"
    for path in sorted(glob.glob("/proc/asound/card*/eld#*")):
        eld = read(path)
        if re.search(r"eld_valid\s+1", eld):
            names = re.findall(r"sad\d+_coding_type\s+\[\w+\] (\S+)", eld)
            channels = re.findall(r"sad\d+_channels\s+(\d+)", eld)
            formats = ",".join("%s/%s" % pair for pair in zip(names, channels)) or "valid but empty"
    running = any("RUNNING" in read(path) for path in glob.glob("/proc/asound/card*/pcm*p/sub*/status"))
    return {"formats": formats, "playing": "yes" if running else "no"}


def soundbar_input(answer):
    """The TV's view of the soundbar, from its list of inputs."""
    for device in answer.get("devices", []):
        for sub in device.get("subList", []):
            if sub.get("cecpDevType") == SOUNDBAR:
                return "%s %s, CEC power %s, plugged %s" % (
                    device.get("id"), sub.get("osdName"), sub.get("cecPower"), device.get("hdmiPlugIn"))
    plugged = [device.get("id") for device in answer.get("devices", []) if device.get("hdmiPlugIn")]
    return "not listed (plugged in: %s)" % (", ".join(map(str, plugged)) or "nothing")


class SoundLog:
    def __init__(self):
        self.bus = Gio.bus_get_sync(Gio.BusType.SESSION)
        self.power = None
        self.address = None
        self.woke = None
        # When the soundbar was last seen gone with the TV on, and whether that was reported.
        self.gone_since = None
        self.missing = False
        self.check = 0
        self.timers = []
        self.last_message = None
        self.repeats = 0

    def start(self):
        for target in (CEC, TV):
            self.bus.signal_subscribe(target[0], PROPERTIES, "PropertiesChanged", target[1], target[2],
                                      Gio.DBusSignalFlags.NONE, self.on_properties)
            # A service that starts later, or again, is read afresh.
            Gio.bus_watch_name_on_connection(self.bus, target[0], Gio.BusNameWatcherFlags.NONE,
                                             lambda _bus, _name, _owner, target=target: self.read_all(target),
                                             lambda _bus, name: say("%s isn't running" % name))
        self.bus.signal_subscribe(CEC[0], CEC[2], "ReceivedMessage", CEC[1], None,
                                  Gio.DBusSignalFlags.NONE, self.on_message)

    def call(self, target, interface, method, args, done, timeout=5000):
        """done gets the unpacked answer, or None and the error."""
        def finished(bus, result):
            try:
                done(bus.call_finish(result).unpack(), None)
            except GLib.Error as error:
                done(None, re.sub(r"^GDBus\.Error:\S+: ", "", error.message))
        self.bus.call(target[0], target[1], interface, method, args, None, Gio.DBusCallFlags.NO_AUTO_START,
                      timeout, None, finished)

    def read_all(self, target):
        def done(answer, error):
            if error:
                say("reading %s failed: %s" % (target[0], error))
            else:
                self.take(target, answer[0])
        self.call(target, PROPERTIES, "GetAll", GLib.Variant("(s)", (target[2],)), done)

    def on_properties(self, _bus, _sender, path, _interface, _signal, parameters):
        self.take(CEC if path == CEC[1] else TV, parameters.unpack()[1])

    def take(self, target, changed):
        shown = {name: value for name, value in changed.items() if name not in ("VendorId", "Volume")}
        if shown:
            say("%s: %s" % ("cec" if target is CEC else "tv",
                            ", ".join("%s %s" % item for item in sorted(shown.items()))))
        if target is CEC and "AudioLogicalAddress" in changed:
            self.address = changed["AudioLogicalAddress"]
        if target is TV and "Power" in changed:
            before, self.power = self.power, changed["Power"]
            if self.power == "on" and before not in ("on", "screen-off"):
                self.on_wake()
            elif self.power not in ("on", "screen-off"):
                self.cancel_timers()
        self.judge()

    def on_message(self, _bus, _sender, _path, _interface, _signal, parameters):
        initiator, destination, _stamp, data = parameters.unpack()
        text = "cec %d→%s: %s" % (initiator, "all" if destination == 15 else destination, describe_message(bytes(data)))
        # Some devices repeat themselves every few seconds: count instead.
        if text == self.last_message:
            self.repeats += 1
            return
        if self.repeats:
            say("  (the same again %d times)" % self.repeats)
        self.last_message, self.repeats = text, 0
        say(text)

    # The soundbar coming and going.

    def present(self):
        return self.address == SOUNDBAR

    def judge(self):
        gone = self.power in ("on", "screen-off") and self.address is not None and not self.present()
        if gone and self.gone_since is None:
            self.gone_since = time.monotonic()
            self.check = GLib.timeout_add_seconds(GRACE, self.on_still_gone)
        elif not gone and self.gone_since is not None:
            if self.check:
                GLib.source_remove(self.check)
                self.check = 0
            if self.missing:
                say("%s after %.0f s" % ("soundbar back" if self.present() else "the TV went off, the soundbar still missing,",
                                        time.monotonic() - self.gone_since))
                if self.present():
                    self.state("back")
                    self.later(10, lambda: self.state("back 10 s"))
            self.gone_since, self.missing = None, False

    def on_still_gone(self):
        gone_for = time.monotonic() - self.gone_since
        if not self.missing:
            self.missing = True
            say("SOUNDBAR MISSING: the TV is on and the soundbar has been gone for %.0f s" % gone_for)
            self.call(TV, TV[2], "ShowToast", GLib.Variant("(s)", ("The soundbar dropped off. Writing it down.",)),
                      lambda _answer, error: error and say("no message on the TV: " + error))
        self.state("missing %.0f s" % gone_for, ask=gone_for >= ASK_AFTER)
        self.check = GLib.timeout_add_seconds(
            MISSING_SLOW_STEP if gone_for >= MISSING_SLOW_AFTER else MISSING_STEP, self.on_still_gone)
        return GLib.SOURCE_REMOVE

    def on_wake(self):
        say("--- the TV is on")
        self.cancel_timers()
        for seconds in WAKE_TIMES:
            self.later(seconds, lambda seconds=seconds: self.state("wake +%d s" % seconds))

    def later(self, seconds, action):
        def run():
            self.timers.remove(timer)
            action()
            return GLib.SOURCE_REMOVE
        timer = GLib.timeout_add_seconds(seconds, run)
        self.timers.append(timer)

    def cancel_timers(self):
        for timer in self.timers:
            GLib.source_remove(timer)
        self.timers = []

    # The state line.

    def state(self, label, ask=False):
        """Asks the TV (and with ask, the soundbar over CEC) and writes one line once all have answered."""
        found = {}
        asked = []

        def ask_for(name, target, method, args, parse):
            asked.append(name)

            def done(answer, error):
                try:
                    found[name] = "failed (%s)" % error if error else parse(answer[0])
                except (ValueError, KeyError, IndexError, TypeError, AttributeError) as problem:
                    found[name] = "not understood (%r)" % problem
                if len(found) == len(asked):
                    self.write_state(label, found)
            self.call(target, target[2], method, args, done)

        def request(uri):
            return GLib.Variant("(ss)", (uri, "{}"))

        # All names are in asked before the first answer: those come through the main loop.
        ask_for("output", TV, "Request", request("ssap://audio/getVolume"),
                lambda text: "{soundOutput} at {volume}{0}".format(
                    " muted" if json.loads(text)["volumeStatus"]["muteStatus"] else "", **json.loads(text)["volumeStatus"]))
        ask_for("settings", TV, "ReadSettings",
                GLib.Variant("(sas)", ("sound", ["soundOutput", "soundOutputDigital", "eArcSupport"])),
                lambda text: " ".join("%s=%s" % item for item in sorted(json.loads(text).items())))
        ask_for("soundbar", TV, "Request", request("ssap://tv/getExternalInputList"),
                lambda text: soundbar_input(json.loads(text)))
        if ask:
            for name, opcode, reply in (("cec power", 0x8F, 0x90), ("cec system audio", 0x7D, 0x7E)):
                ask_for(name, CEC, "SendReceiveRawMessage",
                        GLib.Variant("(ayyyq)", (bytes([opcode]), SOUNDBAR, reply, 1500)),
                        lambda data: describe_message(bytes(data)))

    def write_state(self, label, found):
        found.update(machine_state())
        found["cec address"] = self.address
        say("state (%s): %s" % (label, "; ".join("%s: %s" % item for item in found.items())))

    # Everything now, on request.

    def on_request(self):
        say("--- asked to write everything down")
        self.state("now", ask=True)
        self.call(TV, TV[2], "Request", GLib.Variant("(ss)", ("ssap://tv/executeOneShot", "{}")), self.on_picture)
        return GLib.SOURCE_CONTINUE

    def on_picture(self, answer, error):
        if error:
            say("no picture of the TV: " + error)
            return
        uri = json.loads(answer[0]).get("imageUri", "")

        def fetch():
            path = os.path.join(SCREENS, time.strftime("%Y-%m-%d-%H%M%S.jpg"))
            try:
                # The TV's certificate is its own; the cable is what makes it the TV.
                with urllib.request.urlopen(uri, timeout=10, context=ssl._create_unverified_context()) as source:
                    data = source.read()
                os.makedirs(SCREENS, exist_ok=True)
                with open(path, "wb") as file:
                    file.write(data)
                say("picture of the TV: " + path)
            except (OSError, ValueError) as problem:
                say("no picture of the TV: %s" % problem)
        threading.Thread(target=fetch, daemon=True).start()


def main():
    log = SoundLog()
    log.start()
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGUSR1, log.on_request)
    say("watching the TV and the soundbar")
    GLib.MainLoop().run()


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Keeps Steam's interface from hanging when its side menu opens.

Steam's Gaming Mode interface is a web page in its own browser (steamwebhelper). The menu is
two popup windows of that browser: the menu itself and a full-screen one behind it. When the
menu opens while a program Steam didn't start has the screen, the browser sometimes starts
moving the keyboard focus between those two popups, thousands of times a second, without
end. Each move costs the interface's page a full style recalculation; the page falls behind,
its process sits at 100 % of a core and the interface stops responding. Steam itself only
notices after one to five minutes, kills that process ("killing unresponsive browser") and
starts a new one. See docs/gabecube-findings.md, "Steam's menu hang, captured".

Two layers:

- The focus fight is broken as it starts. X's RECORD extension shows every program's
  SetInputFocus; more than FIGHT_CHANGES from one program within FIGHT_WINDOW seconds, between
  two or more windows, is a fight (normal menu openings make at most 12 in any 0.1 s; a fight
  45-115 in its first 0.02 s). The narrowest of those windows, the menu popup, is unmapped,
  which ends the fight at once, and mapped back REMAP_AFTER seconds later: the browser maps
  its popups once and never again, so it would otherwise never show the menu again. Caught
  within milliseconds, the page catches up in about a second.

- A hang that gets through anyway is ended: the main thread of one of Steam's page processes
  at or above THRESHOLD of a core for HANG_SECONDS, without a break, gets killed, and Steam
  starts a new one. In healthy use those threads never come close. Only the processes that
  show pages or draw them are watched: not Steam's main browser process and not the "zygotes"
  the others are forked from.

A third part looks after cecd, SteamOS's CEC daemon, which the same menu breaks too. The menu
asks cecd to wake the TV each time it opens, and a wake keeps cecd's device busy for about
2.3 s. Opened faster than that, more than ten wakes queue up; cecd's device loop takes the
lagging queue for the end, deregisters the device and never takes it back
(linux-cec, cecd/src/device.rs: `let Ok(message) = message else { break; }`). From then on
nothing reaches the TV over CEC: no wake, no standby, no volume. When a /dev/cecN has had no
`.../CecDaemon1/Devices/CecN` on the session bus for CECD_CHECKS checks in a row, cecd is
restarted, which brings the device back at once.

Every break, kill and restart is written to the journal.
"""

import argparse
import collections
import ctypes
import glob
import os
import signal
import struct
import subprocess
import sys
import threading
import time

COMM = "steamwebhelper"
TICKS = os.sysconf("SC_CLK_TCK")


def read(path):
    with open(path) as file:
        return file.read()


def helpers():
    """pid -> (parent pid, CPU ticks of the main thread, start time in ticks), for each helper."""
    found = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            if read(f"/proc/{entry}/comm").strip() != COMM:
                continue
            # After the name in parentheses: state, ppid, … (fields 3 onward of proc(5) stat).
            process = read(f"/proc/{entry}/stat").rsplit(")", 1)[1].split()
            thread = read(f"/proc/{entry}/task/{entry}/stat").rsplit(")", 1)[1].split()
        except (OSError, IndexError):
            continue  # gone in the meantime
        found[int(entry)] = (int(process[1]), int(thread[11]) + int(thread[12]), int(process[19]))
    return found


class FocusFightBreaker:
    """Breaks the browser's focus fight as it starts (the first layer; see the header)."""

    SET_INPUT_FOCUS = 42  # X11 core request opcode
    FROM_CLIENT = 1       # RECORD category of a request
    ALL_CLIENTS = 3       # XRecordAllClients

    def __init__(self, display, changes, window, remap_after):
        self.display = display.encode()
        self.changes = changes
        self.window = window
        self.remap_after = remap_after
        self.recent = collections.deque()  # (monotonic time, client, focused window)
        self.busy_until = 0.0              # while a break is under way

        self.x11 = ctypes.CDLL("libX11.so.6")
        self.xtst = ctypes.CDLL("libXtst.so.6")
        x11, xtst = self.x11, self.xtst
        x11.XOpenDisplay.restype = ctypes.c_void_p
        x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
        x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
        x11.XFree.argtypes = [ctypes.c_void_p]
        x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
        x11.XMapWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        x11.XUnmapWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        uint = ctypes.POINTER(ctypes.c_uint)
        x11.XGetGeometry.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_ulong),
                                     ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int), uint, uint, uint, uint]
        xtst.XRecordAllocRange.restype = ctypes.POINTER(RecordRange)
        xtst.XRecordCreateContext.restype = ctypes.c_ulong
        xtst.XRecordCreateContext.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(ctypes.c_ulong), ctypes.c_int,
                                              ctypes.POINTER(ctypes.POINTER(RecordRange)), ctypes.c_int]
        xtst.XRecordEnableContext.argtypes = [ctypes.c_void_p, ctypes.c_ulong, RECORD_CALLBACK, ctypes.c_void_p]
        xtst.XRecordFreeContext.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        xtst.XRecordFreeData.argtypes = [ctypes.POINTER(InterceptData)]
        self.callback = RECORD_CALLBACK(self.on_record)  # kept: ctypes must not free it

    # How often to try Steam's X display again while it isn't there.
    RETRY_SECONDS = 5

    def run(self):
        """Records for as long as Steam's X display is there, and waits for it while it isn't.
        At boot this service starts before gamescope's X server; giving up then left the
        breaker off until the next restart (log, "The watchdog's breaker was off").
        Runs on a thread of its own: it blocks."""
        waiting = False
        while True:
            result = self.record()
            if result == "refused":
                return
            if result == "no display" and not waiting:
                print(f"focus fights: waiting for X display {self.display.decode()}; meanwhile only ending hangs",
                      file=sys.stderr, flush=True)
            waiting = result == "no display"
            time.sleep(self.RETRY_SECONDS)

    def record(self):
        """One recording, until the X server goes away: "ended", "no display" or "refused"."""
        control = self.x11.XOpenDisplay(self.display)
        data = self.x11.XOpenDisplay(self.display)
        # Unmapping and mapping happen on the recording thread; this is its connection.
        action = self.x11.XOpenDisplay(self.display)
        self.action = action
        context = 0
        try:
            if not control or not data or not action:
                return "no display"
            ranges = self.xtst.XRecordAllocRange()
            if not ranges:
                return "refused"
            try:
                ranges.contents.core_requests.first = ranges.contents.core_requests.last = self.SET_INPUT_FOCUS
                clients = ctypes.c_ulong(self.ALL_CLIENTS)
                context = self.xtst.XRecordCreateContext(control, 0, ctypes.byref(clients), 1, ctypes.byref(ranges), 1)
                self.x11.XSync(control, 0)
            finally:
                self.x11.XFree(ranges)
            if not context:
                print("focus fights: X's RECORD extension refused; only ending hangs", file=sys.stderr, flush=True)
                return "refused"
            print(f"watching for focus fights: more than {self.changes} focus changes from one program "
                  f"in {self.window:g} s", flush=True)
            self.xtst.XRecordEnableContext(data, context, self.callback, None)
            print("focus fights: X recording ended", file=sys.stderr, flush=True)
            return "ended"
        finally:
            self.action = None
            if context and control:
                self.xtst.XRecordFreeContext(control, context)
            for display in (action, data, control):
                if display:
                    self.x11.XCloseDisplay(display)

    def on_record(self, _closure, intercepted):
        try:
            record = intercepted.contents
            if record.category != self.FROM_CLIENT or not record.data_len:
                return
            request = ctypes.string_at(record.data, record.data_len * 4)
            if request[0] != self.SET_INPUT_FOCUS:
                return
            now = time.monotonic()
            self.recent.append((now, record.id_base, struct.unpack_from("<I", request, 4)[0]))
            while self.recent and now - self.recent[0][0] > self.window:
                self.recent.popleft()
            if now < self.busy_until:
                return
            client, count = collections.Counter(c for _, c, _ in self.recent).most_common(1)[0]
            windows = {w for _, c, w in self.recent if c == client}
            if count > self.changes and len(windows) >= 2:
                self.break_fight(windows, count)
        finally:
            self.xtst.XRecordFreeData(intercepted)

    def width(self, window):
        root, x, y = ctypes.c_ulong(), ctypes.c_int(), ctypes.c_int()
        w, h, border, depth = ctypes.c_uint(), ctypes.c_uint(), ctypes.c_uint(), ctypes.c_uint()
        if not self.x11.XGetGeometry(self.action, window, ctypes.byref(root), ctypes.byref(x), ctypes.byref(y),
                                     ctypes.byref(w), ctypes.byref(h), ctypes.byref(border), ctypes.byref(depth)):
            return 1 << 31
        return w.value

    def break_fight(self, windows, count):
        menu = min(windows, key=self.width)
        print(f"Steam's menu popups are fighting over the focus ({count} changes in {self.window:g} s): "
              f"hiding window {menu:#x} for {self.remap_after:g} s", flush=True)
        self.x11.XUnmapWindow(self.action, menu)
        self.x11.XSync(self.action, 0)
        # A fight that starts again right after the menu is back is caught at once.
        self.busy_until = time.monotonic() + self.remap_after + 0.05
        threading.Timer(self.remap_after, self.remap, args=(menu,)).start()

    def remap(self, window):
        # A connection of its own: this runs on the timer's thread.
        display = self.x11.XOpenDisplay(self.display)
        if display:
            self.x11.XMapWindow(display, window)
            self.x11.XSync(display, 0)
            self.x11.XCloseDisplay(display)


class Range8(ctypes.Structure):
    _fields_ = [("first", ctypes.c_ubyte), ("last", ctypes.c_ubyte)]


class Range16(ctypes.Structure):
    _fields_ = [("first", ctypes.c_ushort), ("last", ctypes.c_ushort)]


class ExtRange(ctypes.Structure):
    _fields_ = [("ext_major", Range8), ("ext_minor", Range16)]


class RecordRange(ctypes.Structure):  # XRecordRange
    _fields_ = [("core_requests", Range8), ("core_replies", Range8), ("ext_requests", ExtRange),
                ("ext_replies", ExtRange), ("delivered_events", Range8), ("device_events", Range8),
                ("errors", Range8), ("client_started", ctypes.c_int), ("client_died", ctypes.c_int)]


class InterceptData(ctypes.Structure):  # XRecordInterceptData
    _fields_ = [("id_base", ctypes.c_ulong), ("server_time", ctypes.c_ulong), ("client_seq", ctypes.c_ulong),
                ("category", ctypes.c_int), ("client_swapped", ctypes.c_int),
                ("data", ctypes.POINTER(ctypes.c_ubyte)), ("data_len", ctypes.c_ulong)]


RECORD_CALLBACK = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.POINTER(InterceptData))


class CecdRescue:
    """Restarts cecd when it has dropped a CEC device that is still there (see the header)."""

    BUS_NAME = "com.steampowered.CecDaemon1"
    DEVICE_PATH = "/com/steampowered/CecDaemon1/Devices/Cec{}"

    def __init__(self, interval, checks, cooldown):
        self.interval = interval
        self.checks = checks
        self.cooldown = cooldown
        self.next_check = 0.0
        self.last_restart = -cooldown
        self.missing_for = 0  # checks in a row with a device missing

    def missing(self):
        """The /dev/cecN that cecd doesn't show, or None when that can't be told."""
        nodes = [node[len("/dev/cec"):] for node in glob.glob("/dev/cec[0-9]*")]
        if not nodes:
            return None
        try:
            tree = subprocess.run(["busctl", "--user", "--list", "tree", self.BUS_NAME],
                                  capture_output=True, text=True, timeout=5)
        except (OSError, subprocess.TimeoutExpired):
            return None
        if tree.returncode != 0:
            return None  # cecd isn't running: systemd starts it, not us
        paths = set(tree.stdout.split())
        return [f"/dev/cec{n}" for n in nodes if self.DEVICE_PATH.format(n) not in paths]

    def check(self, now):
        if now < self.next_check:
            return
        self.next_check = now + self.interval
        missing = self.missing()
        self.missing_for = self.missing_for + 1 if missing else 0
        if self.missing_for < self.checks or now - self.last_restart < self.cooldown:
            return
        print(f"cecd has dropped {', '.join(missing)} (still there): restarting cecd", flush=True)
        result = subprocess.run(["systemctl", "--user", "restart", "cecd.service"], capture_output=True, text=True)
        if result.returncode != 0:
            print(f"could not restart cecd: {result.stderr.strip()}", file=sys.stderr, flush=True)
        self.last_restart = now
        self.missing_for = 0


def start_breaker(options):
    try:
        breaker = FocusFightBreaker(options.display, options.fight_changes, options.fight_window, options.remap_after)
    except OSError as error:
        print(f"focus fights: {error}; only ending hangs", file=sys.stderr, flush=True)
        return
    threading.Thread(target=breaker.run, name="focus-fights", daemon=True).start()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--hang-seconds", type=float, default=15, help="how long a process may spin (default 15)")
    parser.add_argument("--threshold", type=float, default=0.9, help="share of one core that counts as spinning (default 0.9)")
    parser.add_argument("--min-age", type=float, default=30, help="leave processes younger than this alone, in seconds (default 30)")
    parser.add_argument("--cooldown", type=float, default=20, help="pause after a kill, in seconds (default 20)")
    parser.add_argument("--interval", type=float, default=1, help="seconds between looks (default 1)")
    parser.add_argument("--display", default=os.environ.get("DISPLAY", ":0"),
                        help="Steam's X display (default $DISPLAY, else :0)")
    parser.add_argument("--fight-changes", type=int, default=30,
                        help="focus changes from one program that make a fight (default 30)")
    parser.add_argument("--fight-window", type=float, default=0.1, help="...within this many seconds (default 0.1)")
    parser.add_argument("--remap-after", type=float, default=0.1,
                        help="how long the menu popup stays hidden, in seconds (default 0.1)")
    parser.add_argument("--no-fights", action="store_true", help="don't break focus fights, only end hangs")
    parser.add_argument("--cecd-interval", type=float, default=10, help="seconds between looks at cecd (default 10)")
    parser.add_argument("--cecd-checks", type=int, default=2,
                        help="looks in a row with a device missing before cecd is restarted (default 2)")
    parser.add_argument("--no-cecd", action="store_true", help="leave cecd alone")
    options = parser.parse_args()

    if not options.no_fights:
        start_breaker(options)
    cecd = None if options.no_cecd else CecdRescue(options.cecd_interval, options.cecd_checks, cooldown=60)
    if cecd:
        print(f"watching cecd: restarting it when it has dropped a CEC device for {options.cecd_checks} "
              f"looks {options.cecd_interval:g} s apart", flush=True)

    print(f"watching {COMM}: ending a page process after {options.hang_seconds:g} s at "
          f"{options.threshold:.0%} of a core or more", flush=True)
    ticks = {}        # pid -> main thread ticks at the last look
    spinning = {}     # pid -> when it started spinning (monotonic seconds)
    last_look = time.monotonic()
    last_kill = -options.cooldown
    while True:
        time.sleep(options.interval)
        now = time.monotonic()
        if cecd:
            cecd.check(now)
        elapsed = now - last_look
        last_look = now
        found = helpers()
        parents = {parent for parent, _, _ in found.values()}
        uptime = float(read("/proc/uptime").split()[0])
        for pid, (parent, used, started) in found.items():
            before = ticks.get(pid)
            share = (used - before) / TICKS / elapsed if before is not None and elapsed > 0 else 0
            if share >= options.threshold:
                spinning.setdefault(pid, now - elapsed)
            else:
                spinning.pop(pid, None)
        ticks = {pid: used for pid, (_, used, _) in found.items()}
        for pid in list(spinning):
            if pid not in found:
                del spinning[pid]

        # Page processes only: a helper started by another helper, with none of its own.
        candidates = [pid for pid in spinning
                      if found[pid][0] in found and pid not in parents
                      and uptime - found[pid][2] / TICKS >= options.min_age
                      and now - spinning[pid] >= options.hang_seconds]
        if not candidates or now - last_kill < options.cooldown:
            continue
        pid = min(candidates, key=lambda candidate: spinning[candidate])
        print(f"Steam's interface process {pid} has been spinning for {now - spinning[pid]:.0f} s: "
              f"ending it (Steam starts a new one)", flush=True)
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError as error:
            print(f"could not end {pid}: {error}", file=sys.stderr, flush=True)
        spinning.pop(pid, None)
        last_kill = now


if __name__ == "__main__":
    main()

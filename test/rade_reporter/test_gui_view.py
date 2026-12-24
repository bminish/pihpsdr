#!/usr/bin/env python3
"""One reporter for every mode: V1 and V2 stations are in one list over one connection, with no choice of which to show, and a change
of RADE mode in piHPSDR is told on that connection. Mock server and a scratch config; no window is shown."""
import json, os, sys, tempfile, time

if not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
    print("no display: skipped"); sys.exit(0)
scratch = tempfile.mkdtemp()
os.environ["XDG_STATE_HOME"] = scratch + "/state"
os.environ["XDG_CONFIG_HOME"] = scratch + "/config"
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "rade-reporter")); sys.path.insert(0, HERE)
import gi
gi.require_version("Gtk", "3.0"); gi.require_version("Gdk", "3.0")
from gi.repository import Gtk, GLib
import core
core.Link.MIN_GAP_S = core.Link.STABLE_S = core.Link.RX_GAP_S = 0.0     # the pacing has its own test (test_reporter.py)
from mock_server import MockServer

fails = 0
def check(c, what):
    global fails
    print("  %-4s %s" % ("ok" if c else "FAIL", what)); fails += (not c)

def pump(n=0.3):
    t = time.time()
    while time.time() - t < n:
        while Gtk.events_pending():
            Gtk.main_iteration_do(False)
        time.sleep(0.01)

def wait(f, to=5.0):
    t = time.time()
    while time.time() - t < to:
        pump(0.05)
        if f():
            return True
    return False

s1 = MockServer().start()
cfg = core.load_config()
cfg["server"] = {"host": "127.0.0.1", "port": s1.port, "secure": False}
cfg["callsign"], cfg["grid"] = "EI6IZ", "IO53hu"
core.save_config(cfg)
os.makedirs(os.path.dirname(core.state_path()), exist_ok=True)
def state(wave):
    json.dump({"running": 1, "updated": time.time(), "waveform": wave, "dial_hz": 14250000, "tx": 0, "call": "EI6IZ",
               "version": "t"}, open(core.state_path(), "w"))
state(2)
import rade_reporter as rr
app = rr.App(show=False)
app._ident_since = 0

def tick(wave):
    state(wave); app._tick(); app._fill(); pump(0.2)
def rows():
    return sorted((r[rr.C_CALL], r[rr.C_MODE]) for r in app.store)
def widgets(w):
    return [w] + [x for c in (w.get_children() if isinstance(w, Gtk.Container) else []) for x in widgets(c)]

print("one connection, one list")
check(not [w for w in widgets(app) if isinstance(w, Gtk.CheckButton) and w.get_label() in ("follow", "v1", "v2")], "no follow / v1 / v2 boxes")
check(wait(lambda: app.roster.snapshot()), "connected")
check(s1.clients[0]["auth"].get("role") == "view", "not reporting: as a viewer")
cl = s1.clients[0]
s1.push(cl, "new_connection", {"sid": "s2", "callsign": "K2TWO", "grid_square": "FN31", "version": "FreeDV 3.0.0"})
s1.push(cl, "tx_report", {"sid": "s2", "mode": "RADEV2", "transmitting": False})
for w in (1, 2, 0):
    tick(w)
    check(rows() == [("K2TWO", "RADEV2"), ("VK5DGR", "RADEV1")], "RADE %s: V1 and V2 stations listed, each once: %s" % (w or "off", rows()))
check(len(s1.clients) == 1, "still the one connection")

print("reporting follows the radio's mode on that connection")
tick(1); app._ident_since = 0; app.rep_chk.set_active(True); tick(1)
check(wait(lambda: len(s1.clients) == 2 and s1.clients[1]["auth"] and s1.clients[1]["auth"].get("role") == "report"), "joined as a reporter")
ev = s1.clients[1]["events"]
def told(mode):
    tick({"RADEV1": 1, "RADEV2": 2}[mode])
    return [e[1]["mode"] for e in ev if e[0] == "tx_report"][-1:] == [mode]
check(wait(lambda: told("RADEV1")), "radio on V1: RADEV1")
check(wait(lambda: told("RADEV2")), "radio on V2: RADEV2")
check(len(s1.clients) == 2 and not s1.clients[1]["left"] and not s1.clients[1]["closed"], "without leaving the reporter")
tick(0)
check(wait(lambda: s1.clients[1]["left"] or s1.clients[1]["closed"]) and not app.present, "RADE off: off the list")
print("reporting is switched off, not paused, without a connection or a valid frequency")
def put(**kw):
    d = {"running": 1, "updated": time.time(), "waveform": 1, "dial_hz": 14236000, "tx": 0, "call": "EI6IZ", "version": "t", "rx_sync": 0, "rx_snr": None}
    d.update(kw); json.dump(d, open(core.state_path(), "w"))
put(); app._tick(); pump(0.2)
app.rep_chk.set_active(True); app._tick()
check(app.rep_chk.get_active() and app.rep_chk.get_sensitive(), "connected, valid frequency: reporting can be on")
put(dial_hz=0); app._tick(); pump(0.2)
check(not app.rep_chk.get_active() and not app.rep_chk.get_sensitive() and not app.reporting, "a dial of 0: switched off and cannot be switched on")
put(); app._tick(); pump(0.2)
check(app.rep_chk.get_sensitive() and not app.rep_chk.get_active() and not app.reporting, "the frequency back: possible again, but it stays off until ticked")
app.rep_chk.set_active(True); app._tick()
put(updated=time.time() - 30); app._tick(); pump(0.2)
check(not app.rep_chk.get_active() and not app.rep_chk.get_sensitive(), "piHPSDR's state gone stale (not connected): switched off")
os.remove(core.state_path()); app._tick()
check(not app.rep_chk.get_sensitive() and not app.reporting, "no state file: off and disabled")
app._quit = lambda *a: None
app.link.close()
s1.stop()
print("FAILED %d" % fails if fails else "all passed")
sys.exit(1 if fails else 0)

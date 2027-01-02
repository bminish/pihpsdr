#!/usr/bin/env python3
"""A station shows once: the list after a reconnect, connections the server never dropped, and our own row. Then, with a display, the
message that goes out when Reporting is ticked. Mock server and scratch config only."""
import os, sys, tempfile, time, json
scratch = tempfile.mkdtemp()
os.environ["XDG_STATE_HOME"] = scratch + "/state"; os.environ["XDG_CONFIG_HOME"] = scratch + "/config"
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "rade-reporter")); sys.path.insert(0, HERE)
import core
core.Link.MIN_GAP_S = core.Link.STABLE_S = core.Link.RX_GAP_S = 0.0
fails = 0
def check(c, what):
    global fails
    print("  %-4s %s" % ("ok" if c else "FAIL", what)); fails += (not c)

made = []
class Fake:
    def __init__(self, host, port, secure, auth, on_event, on_state):
        self.sent, self.on_event, self.on_state, self.sid = [], on_event, on_state, "me1"; made.append(self)
    def start(self): pass
    def stop(self): pass
    def emit(self, ev, data): self.sent.append((ev, data))
def conn(sid, call, at, version="FreeDV 3", last=None, **kw):
    return dict(sid=sid, callsign=call, version=version, grid_square="IO53hu", connect_time="2027-01-02T%s+00:00" % at, last_update="2027-01-02T%s+00:00" % (last or at), **kw)
ros = core.Roster()
link = core.Link(ros, lambda n, d: None, lambda s, m: None, "t", client_factory=Fake)
srv = {"host": "h", "port": 1, "secure": False}
go = lambda role="report", msg="": link.set_target(srv, role, "EI6IZ", "IO53hu", 7053000, "RADEV2", False, msg, live=True, rx_only=True)
calls = lambda: sorted(s.callsign for s in ros.current()[0])

print("a reconnect")
go(); c = made[-1]
def session(a, b):
    c.on_state("connected", ""); c.sid = a
    c.on_event("bulk_update", [["new_connection", conn(a, "EI6IZ", "08:00:00")], ["new_connection", conn(b, "G4MKT", "08:00:00")]])
    c.on_event("connection_successful", {})
session("me1", "x1"); c.on_state("error", "gone"); c.on_state("disconnected", "")
check(calls() == [], "the link is lost: the list is empty, nothing old is kept")
c.on_state("connecting", ""); session("me2", "x2")
check(calls() == ["EI6IZ", "G4MKT"] and len(ros.snapshot()) == 2, "back again under new ids: everyone once (%s)" % calls())

print("our own reception report")
link.report_rx("", "RADEV2", 5.0)
me = [s for s in ros.snapshot() if s.callsign == "EI6IZ"][0]; me.rx_only = True
check(c.sent[-1][0] == "rx_report" and me.receiving_now(time.time()), "our row is blue when we report, as receive only too, without the server's echo")

print("an old connection's last words")
go("view"); d = made[-1]
d.on_event("new_connection", conn("y", "DL1ABC", "09:00:00")); c.on_event("new_connection", conn("z", "OLD1", "08:00:00")); c.on_state("stopped", "")
check(calls() == ["DL1ABC"] and link.state != "stopped", "are not taken for the new one's")

print("connections the server never dropped")
def listed(*cs):
    r = core.Roster()
    for x in cs: r.event("new_connection", x)
    return r, [s.sid for s in r.current()[0]], r.current()[1]
A = conn("a", "GM8DOR", "01:00:00", last="01:05:00")
check(listed(A, conn("b", "GM8DOR", "08:24:00"))[1:] == (["b"], 1), "connected again later and silent since: only the newer one")
check(listed(A, conn("b", "GM8DOR", "01:02:00"))[2] == 0, "heard from after the other connected: two in use, both shown")
check(listed(A, conn("b", "GM8DOR", "08:24:00", version="HamDV"))[2] == 0, "another program: both shown")
check(listed(A, conn("b", "G4MKT", "08:24:00"))[2] == 0, "another call: both shown")
check(listed(conn("a", "", "01:00:00"), conn("b", "", "08:00:00"))[2] == 0, "no call: left alone")
r, _, _ = listed(A, conn("b", "GM8DOR", "08:24:00"))
r.event("freq_change", {"sid": "a", "freq": 7053000, "last_update": "2027-01-02T08:30:00+00:00"})
check(r.current()[1] == 0, "the old one speaks again: it is shown again")

if os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY"):
    import gi
    gi.require_version("Gtk", "3.0"); gi.require_version("Gdk", "3.0")
    from gi.repository import Gtk, GLib
    from mock_server import MockServer
    print("the message when Reporting is ticked")
    mock = MockServer().start()
    cfg = core.load_config(); cfg["server"] = {"host": "127.0.0.1", "port": mock.port, "secure": False}
    cfg.update(grid="IO53HU", message="old words"); core.save_config(cfg)
    os.makedirs(os.path.dirname(core.state_path()), exist_ok=True)
    def put():
        with open(core.state_path() + ".t", "w") as f:
            json.dump(dict(running=1, updated=time.time(), waveform=2, dial_hz=7053000, tx=0, call="EI6IZ", rx_sync=0, rx_snr=None), f)
        os.replace(core.state_path() + ".t", core.state_path())
        return True
    put(); GLib.timeout_add(500, put)
    import rade_reporter as rr
    app = rr.App(show=False)
    def run(cond, t=8.0):
        end = time.time() + t
        while time.time() < end and not cond():
            while Gtk.events_pending(): Gtk.main_iteration()
            time.sleep(0.02)
        return cond()
    said = lambda: [e[1]["message"] for c in mock.clients for e in c["events"] if e[0] == "message_update"]
    freqs = lambda: sum(e[0] == "freq_change" for c in mock.clients for e in c["events"])
    check(callable(app.present), "the window can be raised (present() is GTK's)")
    run(lambda: app.rep_chk.get_sensitive() and getattr(app, "_stable", ("",))[0])
    app.msg_e.set_text("")                                     # emptied, neither Send nor Clear pressed
    app.rep_chk.set_active(True)
    check(run(lambda: freqs() == 1), "reporting"); run(lambda: False, 1.2)
    check(said() == [] and core.load_config()["message"] == "", "an empty box: no message, and the old one is forgotten (%s)" % said())
    app.rep_chk.set_active(False); run(lambda: not app.listed)
    app.msg_e.set_text("QRV 160"); app.rep_chk.set_active(True)
    check(run(lambda: said() == ["QRV 160"]), "text in the box, Send not pressed: that is the message (%s)" % said())
    app.link.close(); mock.stop()
else:
    print("no display: window part skipped")
print("FAILED %d" % fails if fails else "all passed")
sys.exit(1 if fails else 0)

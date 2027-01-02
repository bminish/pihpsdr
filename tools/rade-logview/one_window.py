"""One log viewer window. A second start hands its runs to the one that is open, which comes to the front, and ends. No GUI here.

The open viewer listens on a socket beside piHPSDR's state file; a lock file says whether there is one, so a socket left by a
viewer that was killed does no harm."""
import fcntl, json, os, socket, time


def paths():
    base = os.environ.get("XDG_STATE_HOME") or os.path.join(os.path.expanduser("~"), ".local", "state")
    d = os.path.join(base, "pihpsdr-rade")
    return d, os.path.join(d, "logview.lock"), os.path.join(d, "logview.sock")


def claim(runs, wait_s=5.0):
    """(lock, socket to listen on) for the first viewer; None when the runs went to the one that is open. If that one cannot be
    reached, or there is no place for the files, (None, None): the caller opens a window of its own."""
    d, lock_path, sock_path = paths()
    try:
        os.makedirs(d, exist_ok=True)
        lock = open(lock_path, "a")
    except OSError:
        return None, None
    end = time.time() + wait_s
    while True:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            break
        except OSError:
            pass
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
                s.settimeout(2.0)
                s.connect(sock_path)
                s.sendall(json.dumps([os.path.abspath(r) for r in runs]).encode() + b"\n")
            return None                                      # it is read when the window is next idle
        except OSError:
            if time.time() > end:                            # it holds the lock and does not listen
                return None, None
            time.sleep(0.1)                                  # it may only just be starting
    try:
        if os.path.exists(sock_path):
            os.unlink(sock_path)                             # we have the lock: its owner is gone
        srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        srv.bind(sock_path)
        os.chmod(sock_path, 0o600)
        srv.listen(8)
        srv.setblocking(False)
    except OSError:
        return lock, None
    return lock, srv


def requests(srv):
    """What other starts have asked for: a list of lists of paths."""
    out = []
    while True:
        try:
            c, _ = srv.accept()
        except OSError:
            return out
        try:
            with c:
                c.settimeout(1.0)
                data = b""
                while not data.endswith(b"\n") and len(data) < 1 << 20:
                    b = c.recv(65536)
                    if not b:
                        break
                    data += b
            got = json.loads(data)
            out.append([p for p in got if isinstance(p, str)] if isinstance(got, list) else [])
        except (OSError, ValueError):
            continue

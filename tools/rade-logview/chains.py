"""Comparing the two RADE V2 receivers of one run: the single decoder and the two-antenna (dual) one. No GUI here.

Which figure to trust. librade's SNR is not one of them: the dual's is a weighted average of the two antennas', so it is never above the
better antenna's and drops when one antenna has no signal, however well it decodes. What both receivers can be held to is the data
symbol: one bit in every 40 ms frame, +1 or -1, decoded by the same network and from the same signal as the speech. Once either receiver
has the callsign (checked by its CRC) every bit that was sent is known (the call_bits event), so each receiver's errors can be counted.

  good = (right - wrong) / sent, over the whole time either receiver had the signal: 1 is every frame right, 0 is no lock. Guessing
  gives about 0.15, as the frame count is allowed to slip. A receiver that loses lock loses those frames. Shown as "right".

It measures the decoding, not the sound: it says where to listen. Without a call in the over there is no such figure and only
the time in lock is left.
"""
import math
import numpy as np
import logdata as ld

FRAME = 320                   # 8 kHz samples per modem frame
FPS = 8000.0 / FRAME
OVER_GAP_S = 1.5
WIN_S = 4.0                   # the sliding window for the good figure
SLIP, JUMP = 20.0, 45.0       # what a slip, or a jump, of the frame count costs, in symbols (see marks())
MIN_S = 4.5                   # a shorter stretch is not scored: one cycle of a call is 4.5 s
MIN_SYMS = 50                 # a receiver's own symbols needed to find where in the cycle the sender is
NAMES = ("single", "dual")


def has_pair(run):
    d = run.rxf.get("dual")
    return d is not None and bool(np.any(d == 1)) and bool(np.any(d == 0))


def chain(run, dual):
    """The rows of one receiver from rx_full.csv. Logs without the column have one receiver, the single."""
    f = run.rxf
    if "t" not in f:
        return {}
    if "dual" not in f:
        return dict(f) if not dual else {}
    # kept until the run has more rows: every graph asks for it
    cache = run.__dict__.setdefault("chain_rows", {})
    if cache.get("of") is not f:
        cache.clear()
        cache["of"] = f
    if dual not in cache:
        m = np.flatnonzero(f["dual"] == dual)
        cache[dual] = {k: v[m] for k, v in f.items()}
    return dict(cache[dual])


def call_bits(run):
    """{call: array of +1 / -1, one cycle}"""
    out = {}
    for _t, kind, v in run.events:
        p = v.split()
        if kind == "call_bits" and len(p) == 2:
            bits = np.array([int(b) for h in p[1] for b in format(int(h, 16), "04b")])
            out[p[0]] = 1 - 2 * bits
    return out


def stretches(run):
    """[(start, end)]: the times either receiver was in lock, joined over gaps under 1.5 s, at least 1 s."""
    f = run.rxf
    if "t" not in f:
        return []
    t = np.sort(f["t"][f["sync"] == 1])
    if not len(t):
        return []
    cut = np.where(np.diff(t) > OVER_GAP_S)[0]
    a, b = np.r_[t[0], t[cut + 1]], np.r_[t[cut], t[-1]]
    # cut where the dual was switched on or off, or got or lost its second antenna: it is not to be judged for the time it was not there
    edges = []
    d = chain(run, 1)
    if len(d.get("t", ())):
        state = np.where(np.isnan(d["lvl1_db"]), 1, 2) if "lvl1_db" in d else np.ones(len(d["t"]))
        new = (np.diff(d["t"]) > OVER_GAP_S) | (np.diff(state) != 0)
        edges = np.unique(np.r_[d["t"][0], d["t"][:-1][new], d["t"][1:][new], d["t"][-1]])
    # and where the receivers' input was restarted: samples are lost, and with them the place in the sender's cycle
    # (the first value of each is the setting at the start of the log, not a change)
    seen, restarts = set(), []
    for t, kind, _v in run.events:
        if kind in ("rate", "ears", "diversity"):
            if kind in seen:
                restarts.append(t)
            seen.add(kind)
    edges = sorted([*edges, *restarts])
    out = []
    for x, y in zip(a, b):
        cuts = [x] + [e for e in edges if x < e < y] + [y]
        out += [(p, q) for p, q in zip(cuts, cuts[1:]) if q - p >= 1.0]
    return out


class _Syms:
    """The data symbols of one receiver (and set of weights) over a stretch."""
    def __init__(self, c, col, a, b):
        m = (c["t"] >= a) & (c["t"] <= b) & ~np.isnan(c[col])
        self.t = c["t"][m]
        self.hard = np.where(c[col][m] >= 0, 1, -1)
        pos = c["rx_pos"][m]                                     # the receiver's samples: frames missed in between are allowed for
        # from frame to frame, not from the start: a receiver exactly half a frame off it would be rounded up and down in turn
        step = np.maximum(1, np.floor(np.diff(pos) / FRAME + 0.5)).astype(int)
        self.n = np.r_[0, np.cumsum(step)].astype(int) if len(pos) else np.zeros(0, int)

    def fit(self, bits, near=None):
        """Where the sender is in its cycle: (sigmas above chance, k), frame n carrying bits[n - k]. near: look only there, +-3 frames."""
        if len(self.n) < (10 if near is not None else MIN_SYMS):
            return 0.0, 0
        fold = np.bincount(self.n % len(bits), weights=self.hard, minlength=len(bits))
        ks = range(len(bits)) if near is None else [(near + d) % len(bits) for d in range(-3, 4)]
        corr = _tables(bits)[0][ks] @ fold
        i = int(np.argmax(corr))
        return corr[i] / math.sqrt(len(self.n)), ks[i]

    def clock(self):
        """Frame number less the time in frames: ties two receivers' frame counts together to within a frame or so."""
        return float(np.median(self.n - self.t * FPS))

    def marks(self, bits, k):
        """Right or wrong, frame by frame, starting from place k. The count slips by one when the receiver moves to the other symbol of the
        pair or its clock drifts past half a frame, and by any amount when its input was interrupted (a rate change, the split going up or
        down). A slip has to earn SLIP symbols, a jump JUMP, so that noise does not buy a better figure (Viterbi over the places)."""
        N, count = len(bits), len(self.n)
        if not count:
            return np.zeros(0)
        rolled, sent, cost = _tables(bits)
        best = -cost[k % N]
        came, jumped = np.empty(count, int), np.empty((count, N), bool)
        moved = np.empty(N)
        for i, (n, h) in enumerate(zip((self.n % N).tolist(), self.hard.tolist())):
            came[i] = j = best.argmax()
            np.subtract(best[j], cost[j], out=moved)
            np.less(best, moved, out=jumped[i])
            np.maximum(best, moved, out=best)
            best += sent[h][n]
        out, j = np.zeros(count), int(best.argmax())
        for i in range(count - 1, -1, -1):
            out[i] = self.hard[i] * bits[(self.n[i] - j) % N]
            if jumped[i, j]:
                j = came[i]
        return out


_kept = {}


def _tables(bits):
    """For one call's bits, kept: rolled[k][n] = bits[n - k]; sent[+1 or -1][n][q] = +-bits[n - q]; cost[j][q], from place j to place q."""
    key = np.asarray(bits).tobytes()
    if key not in _kept:
        N = len(bits)
        q = np.arange(N)
        rolled = np.asarray(bits, float)[(q[None, :] - q[:, None]) % N]
        d = q[None, :] - q[:, None]                              # from -(N-1) to N-1; a slip may also cross the end of the cycle
        cost = np.where(np.isin(d, [-3, -2, -1, 0, 1, 2, 3, 1 - N, 2 - N, 3 - N, N - 3, N - 2, N - 1]), SLIP, JUMP)
        _kept[key] = (rolled, {1: rolled.T.copy(), -1: -rolled.T}, cost)
    return _kept[key]


def _marks(syms, bits, least):
    """{receiver: +1 right / -1 wrong for each of its symbols} if this call's bits are there, else None. The receiver that fits best
    finds the sender's place in the cycle, and the others are judged at the same place, so one that hardly decodes still gets its figure."""
    fits = {n: y.fit(bits) for n, y in syms.items()}
    ref = max(fits, key=lambda n: fits[n][0], default=None)
    if ref is None or fits[ref][0] < least:
        return None
    out = {}
    for n, y in syms.items():
        k = fits[n if fits[n][0] >= least else ref][1]          # its own place if it is clear
        if fits[n][0] < least and len(y.n):
            z, k = y.fit(bits, near=int(round(k + y.clock() - syms[ref].clock())))
        out[n] = y.marks(bits, k)
    return out


def chain_overs(run):
    """The stretches of a run compared (see _chain_over()); the finished ones are kept, as a live run is loaded again and again."""
    cache = run.__dict__.setdefault("chain_cache", {})
    bits, cs, out = call_bits(run), None, []
    for a, b in stretches(run):
        ncalls = sum(1 for t, k, _v in run.events if k in ("call", "single_call") and a <= t <= b + 2 * ld.CALL_WAIT_S)
        key = (round(a, 2), round(b, 2), ncalls, len(bits))
        if key not in cache:
            if cs is None:
                cs = {"single": chain(run, 0), "dual": chain(run, 1)}
                cs["old"] = cs["single"]
            cache[key] = _chain_over(run, a, b, bits, cs)
        out.append(cache[key])
    return out


def _chain_over(run, a, b, bits, cs):
    """One time either receiver had a signal, as a dict: t_start, t_end, calls heard (call, with the time each receiver took to
    decode it), lvl1 lvl2 ant1 ant2 (medians over it, NaN if not known), and for each of 'single', 'dual' and, when the log has the single's
    other weights' symbols, 'old': lock (s), snr, good (None: no call to check against), marks (times, +-1)."""
    o = {"t_start": a, "t_end": b}
    in_it = {n: (c["t"] >= a) & (c["t"] <= b) for n, c in cs.items() if "t" in c}
    if "dual" in in_it and in_it["dual"].sum() < 2 + 0.5 * (b - a):    # a row a second at the least if it was running; 2: the ends
        del in_it["dual"]
    names = [n for n, m in in_it.items() if m.any() and (n != "old" or not np.all(np.isnan(cs[n].get("sym_old", np.array([math.nan])))))]
    pair = "single" in names and "dual" in names
    o["pair"] = pair
    o["calls"] = {n: [] for n in NAMES}
    for t, k, v in run.events:
        if k in ("call", "single_call") and v.split() and a <= t <= b + ld.CALL_WAIT_S:
            # with both running "call" is the dual's; with one it is that one's
            n = "single" if k == "single_call" or "dual" not in names else "dual"
            o["calls"][n].append((v.split()[0], t - a))
    heard = sorted({c for n in NAMES for c, _t in o["calls"][n]})
    syms = {}
    for n in names:
        c = cs[n]
        m = in_it[n] & (c["sync"] == 1)
        dt = np.diff(c["t"][m])
        o[n] = {"lock": float(dt[dt < 0.5].sum()), "snr": float(c["snr_db"][m].mean()) if m.any() else math.nan, "good": None, "marks": None}
        col = "sym_old" if n == "old" else "sym"
        if col in c:
            syms[n] = _Syms(c, col, a, b)
    # a call heard in another over of the run can be this sender's too, but has to fit better: chance alone gives about 3, over 112 to 448 places
    fit = {c: g for c, g in ((c, _marks(syms, b, 4.5 if c in heard else 5.5)) for c, b in bits.items()) if g}
    if b - a < MIN_S:
        fit = {}
    got = list(fit.values())
    o["fit"] = sorted(fit)
    if got:
        # two stations can follow each other without a break: each 4 s goes to the call that fits it best
        edges = np.arange(a, b + WIN_S, WIN_S)
        pick = []
        for lo in edges:
            sums = [sum(float(g[n][(syms[n].t >= lo) & (syms[n].t < lo + WIN_S)].sum()) for n in g) for g in got]
            pick.append(int(np.argmax(sums)))
        for n in syms:
            w = np.clip(((syms[n].t - a) // WIN_S).astype(int), 0, len(pick) - 1)
            r = np.array([got[pick[j]][n][i] for i, j in enumerate(w)], float)
            o[n]["marks"] = (syms[n].t, r)
            o[n]["good"] = float(np.clip(r.sum() / max(1.0, (b - a) * FPS), 0.0, 1.0))
    d = cs["dual"]
    for k, c in (("lvl1", "lvl1_db"), ("lvl2", "lvl2_db"), ("ant1", "ant1_snr"), ("ant2", "ant2_snr"), ("w2", "div_w2")):
        v = d[c][in_it["dual"]] if "dual" in in_it and c in d else np.array([])
        v = v[~np.isnan(v)]
        o[k] = float(np.median(v)) if len(v) else math.nan
    return o


def good_line(o, name):
    """The good figure over a sliding WIN_S seconds of one stretch, as (times, values) for a graph; None without a call."""
    if name not in o or o[name]["marks"] is None:
        return None
    t, r = o[name]["marks"]
    x = np.arange(o["t_start"] + WIN_S / 2, max(o["t_start"] + WIN_S / 2, o["t_end"] - WIN_S / 2) + 0.01, 0.25)
    c = np.r_[0.0, np.cumsum(r)]
    lo, hi = np.searchsorted(t, x - WIN_S / 2), np.searchsorted(t, x + WIN_S / 2)
    return x, np.clip((c[hi] - c[lo]) / (WIN_S * FPS), 0.0, 1.0)


def worst_moments(o, n=3, least=0.25):
    """[(time, single, dual)]: the windows where the single did better than the dual by at least `least`, the worst first, 10 s apart."""
    s, d = good_line(o, "single"), good_line(o, "dual")
    if s is None or d is None:
        return []
    gap, out = s[1] - d[1], []
    for i in np.argsort(-gap):
        if gap[i] < least or len(out) == n:
            break
        if all(abs(s[0][i] - t) >= 10.0 for t, _a, _b in out):
            out.append((float(s[0][i]), float(s[1][i]), float(d[1][i])))
    return out


def setting(run, kind, t):
    """A setting's value at time t, from the events; "" if the log does not say."""
    v = ""
    for te, k, x in run.events:
        if k == kind and te <= t + 1.0:                            # the settings are polled: those at the start are a little late
            v = x
    return v


def reasons(run, o):
    """What in the log could explain the dual doing badly here. Things to look at, not findings."""
    out = []
    if not o["pair"]:
        return out
    d_snr, d_lvl = o["ant2"] - o["ant1"], o["lvl2"] - o["lvl1"]
    if math.isnan(d_lvl):
        return ["the dual had one antenna only (given to it twice)"]
    weak, strong = (1, 2) if d_snr > 0 else (2, 1)
    rel = d_lvl if weak == 2 else -d_lvl                           # level of the one with the poorer SNR against the other
    if not math.isnan(o["w2"]):                                    # the receiver that levels and weighs each antenna itself
        share = o["w2"] if weak == 2 else 1.0 - o["w2"]
        if abs(d_snr) >= 3.0 and share > 0.3:
            out.append("antenna %d has %.0f dB less SNR and still has %.0f %% of the say in the dual's lock and timing" % (weak, abs(d_snr), 100 * share))
        elif abs(d_snr) >= 6.0:
            out.append("antenna %d has %.0f dB less SNR: there is little for the dual to gain from it" % (weak, abs(d_snr)))
        if abs(d_lvl) >= 20.0:
            out.append("antenna 2 is %+.0f dB against antenna 1: more than librade's own levelling can take out" % d_lvl)
        return out
    if abs(d_snr) >= 3.0 and rel > -6.0:                           # the first two-antenna receiver (rade_c bb8078a)
        out.append("antenna %d has %.0f dB less SNR at %+.0f dB level: librade's lock test averages the two, so it costs the dual lock" % (weak, abs(d_snr), rel))
    if abs(d_lvl) >= 6.0 and not (abs(d_snr) >= 3.0 and rel < 0):
        out.append("antenna 2 is %+.0f dB against antenna 1: more than the dual decoder is trained for (AGC link %s, ATT %s / %s)" % (
            d_lvl, {"1": "on", "0": "off"}.get(setting(run, "agc_link", o["t_start"]), "?"),
            setting(run, "att1", o["t_start"]) or "?", setting(run, "att2", o["t_start"]) or "?"))
    return out


def _f(v, fmt="%.2f"):
    return "-" if v is None or math.isnan(v) else fmt % v


def over_report(run, o):
    """The comparison of one stretch as lines of text."""
    get = lambda n, k: o[n][k] if n in o else None
    L = ["%s  %.1f s%s" % (ld.utc_str(o["t_start"]), o["t_end"] - o["t_start"], ("" if not o["fit"] else "   checked against " + ", ".join(o["fit"])) + ("" if o["pair"] else "   (one receiver running)"))]
    L.append("  %-16s %8s %8s %8s   %s" % ("receiver", "right", "lock s", "SNR dB", "call (after s)"))
    for n, name in (("old", "single, old"), ("single", "single, PR #50"), ("dual", "dual")):
        if n not in o:
            continue
        calls = "" if n == "old" else ", ".join("%s (%.0f)" % c for c in o["calls"][n])
        if n == "single" and "old" not in o:
            name = "single"
        L.append("  %-16s %8s %8.1f %8s   %s" % (name, _f(get(n, "good")), get(n, "lock"), _f(get(n, "snr"), "%.1f"), calls))
    if o["pair"]:
        L.append("  antenna SNR %s / %s dB, level 2 against 1 %s dB, heard: %s" % (
            _f(o["ant1"], "%.1f"), _f(o["ant2"], "%.1f"), _f(o["lvl2"] - o["lvl1"], "%+.1f"), setting(run, "v2_listen", o["t_start"]) or "?"))
        g, h = get("single", "good"), get("dual", "good")
        poor = (h < g - 0.05) if g is not None and h is not None else get("dual", "lock") < get("single", "lock") - 2.0
        for t, x, y in worst_moments(o):
            L.append("  listen at %s: single %.2f, dual %.2f" % (ld.utc_str(t)[11:19], x, y))
        if poor:
            L += ["  dual worse; look at: " + r for r in reasons(run, o) or ["nothing in the log stands out"]]
    return L


def _totals(tot, what):
    w = np.array(tot)
    return "%s, %d stretches with a call, %.0f s: single right %.2f, dual right %.2f; dual better in %d, worse in %d (by more than 0.05)" % (
        what, len(w), w[:, 0].sum(), *(np.average(w[:, k], weights=w[:, 0]) for k in (1, 2)), np.sum(w[:, 2] > w[:, 1] + 0.05), np.sum(w[:, 2] < w[:, 1] - 0.05))


def report(run, tot=None):
    """The whole run: every stretch of 3 s or more, then the totals over those with a call to check against (added to tot too)."""
    L, own = ["Run %s" % run.name], []
    for o in chain_overs(run):
        if o["t_end"] - o["t_start"] >= 3.0:
            L += over_report(run, o)
            if o["pair"] and all(o.get(n, {}).get("good") is not None for n in NAMES):
                own.append((o["t_end"] - o["t_start"], o["single"]["good"], o["dual"]["good"]))
    if own:
        L.append(_totals(own, "Both receivers"))
    if tot is not None:
        tot.extend(own)
    return "\n".join(L)


if __name__ == "__main__":
    import sys
    if len(sys.argv) < 2:
        sys.exit("usage: chains.py RUN|RUN.tar.gz|FOLDER ...   compare the single and dual RADE V2 receivers, over by over")
    everything, n = [], 0
    for arg in sys.argv[1:]:
        for q in ld.find_runs(arg):
            r = ld.load_run(q)
            if has_pair(r) or q in sys.argv:                       # in a folder, only the runs that have both
                print(report(r, everything) + "\n")
                n += 1
    if everything and n > 1:
        print(_totals(everything, "All %d runs" % n))

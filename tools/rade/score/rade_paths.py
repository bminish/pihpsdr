#!/usr/bin/env python3
"""The radio path of a RADE V2 recording, echo by echo, on each antenna; and such paths kept, to send other speech through.

  rade_paths.py measure REC_ears48.wav ... [--save SET.npz] [--min-s 20] [--append]
  rade_paths.py show SET.npz
  rade_paths.py check                     known paths, simulated, measured back (needs rade_c's training environment)

How: V2 sends no pilots. But what the decoder makes of the speech can be encoded again, and that is very nearly what the station
sent: a known signal. Comparing it with what each antenna received gives the path at V2's 14 carriers every 0.24 s.
V2 is 875 Hz wide, so echoes closer than about 1.1 ms are not told apart, and delays repeat at 16 ms. Known echoes come back mostly within
0.3 ms and 10 % of the power, 0.6 ms and 15 % at worst ("check"). "spread" is over 7 s at a time; the list of echoes is over the whole over, so a
change of the sender's timing is in it too, unless it was a steady clock difference, which is taken out and given in ppm. Only what was decoded can be measured, so the worst of the fades are missing. The recordings are behind the
receivers' AGC: linked, it leaves the antennas' differences alone but evens the slow fades both have in common.

score_v2.py sim --paths SET.npz sends its voices through a saved set. It is a test set: do not train on it.
"""
import argparse, json, subprocess, sys, tempfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import score_v2 as sv

FS = 8000
FC = 1062.5 + 62.5 * np.arange(14)              # the carriers, Hz
F0 = FC - FC.mean()
STEP = 0.24                                     # s between measurements: 6 frames
DEMOD = np.exp(-2j * np.pi * FC[:, None] * np.arange(128) / FS).T
GRID = np.arange(-8, 8, 0.25)                   # ms
BEAM = np.exp(2j * np.pi * F0[:, None] * GRID / 1000)
WIN = np.hanning(16)[1:-1]
LATENCY = 504                                   # samples from the start of a frame to its coming out of librade (rade_pair included)
TAP_MS = 16 / 14                                # the taps of a saved path: these delays give the 14 carriers exactly
LEAD = 4                                        # taps kept before the strongest


# ------------------------------------------------------------------------------------------------------------- measuring

def reencode(raw, rate, conj, tmp):
    stem = Path(tmp) / "re"
    subprocess.run([str(sv.T / "rade_v2_reencode"), str(raw), str(rate), str(stem)] + (["--conj"] if conj else []),
                   check=True, capture_output=True)
    return np.fromfile(f"{stem}.tx", "<c8").reshape(-1, 320), np.fromfile(f"{stem}.sym", "<f4").reshape(-1, 2)


def to_8k(z, rate):
    """Both antennas at 8 kHz with fixed gain (rade_pair's would take the fades out)."""
    if rate == FS:
        return z
    from scipy.signal import firwin, upfirdn
    d = rate // FS
    h = firwin(24 * d + 1, 3200, fs=rate)
    return np.stack([upfirdn(h, z[:, k], 1, d)[12:12 + len(z) // d] for k in (0, 1)], 1)


def echoes(H, noise):
    """(delay ms, share of the power) of each path, and the rms delay spread. noise: the error of each H, as power."""
    from scipy.optimize import nnls
    k = np.abs(WIN @ np.exp(2j * np.pi * F0[:, None] * (GRID[:, None] - GRID[None, :]).reshape(1, -1) / 1000)) ** 2
    p = (np.abs((H * WIN) @ BEAM) ** 2).mean(0) - noise * (WIN ** 2).sum()
    amp, _ = nnls(k.reshape(64, 64) / k.max(), np.maximum(p, 0))
    used, got = np.zeros(64, bool), []
    for i in np.argsort(-amp):                                  # taps next to each other are one path
        if amp[i] <= 0 or used[i]:
            continue
        near = [(i + d) % 64 for d in range(-3, 4) if not used[(i + d) % 64]]
        s = amp[near].sum()
        got.append((GRID[i] + sum(amp[j] * ((GRID[j] - GRID[i] + 8) % 16 - 8) for j in near) / s, s))
        used[near] = True
    if not got:
        return [], float("nan")
    tot = sum(s for _, s in got)
    got = [(d, s / tot) for d, s in got if s / tot > 0.03]
    got = sorted(((d - got[0][0] + 8) % 16 - 8 + got[0][0], s) for d, s in got)
    d, s = np.array(got).T
    s /= s.sum()
    return [(float(x), float(y)) for x, y in zip(d, s)], float(np.sqrt((s * (d - (s * d).sum()) ** 2).sum()))


def channel(z, tx, start):
    """H [T, 2 antennas, 14 carriers], the power received over the power sent, and the frequency offset."""
    X = np.stack([tx[:, o + 32:o + 160] @ DEMOD for o in (0, 160)], 1)
    ix = start[:, None] + np.arange(128) + 24                   # 1 ms before the end of the prefix: echoes to 3 ms do no harm

    def rx(ant, f):
        return np.stack([(z[ix + o, ant] * np.exp(-2j * np.pi * f * (ix + o) / FS)) @ DEMOD for o in (0, 160)], 1)

    c = [rx(k, 0.0) * np.conj(X) for k in (0, 1)]
    f = np.angle(sum((v[:, 1] * np.conj(v[:, 0])).sum() for v in c)) / (2 * np.pi * 0.02)
    c = [(rx(k, f) * np.conj(X)).sum(1) for k in (0, 1)]
    f += np.angle(sum((v[1:] * np.conj(v[:-1])).sum() for v in c)) / (2 * np.pi * 0.04)
    n = len(start) // 6
    by6 = lambda v: v[:n * 6].reshape(n, 6, 14).sum(1)
    P = by6((np.abs(X) ** 2).sum(1))
    Y = [rx(k, f) for k in (0, 1)]
    H = np.stack([by6((y * np.conj(X)).sum(1)) / P for y in Y], 1)
    return H, np.stack([by6((np.abs(y) ** 2).sum(1)) / P for y in Y], 1), float(f)


def creep(H, t):
    """A steady difference between the sender's sample clock and ours, in ppm, and H without it. Only when it leaves the echoes clearly sharper and both
    halves of the over agree on it: another path becoming the strongest looks like it, but not twice the same. 0 when not sure."""
    c = np.arange(-160, 161, 5.0)

    def turned(x, tt, ppm):
        return x * np.exp(2j * np.pi * F0 * (ppm / 1000 * (tt - tt.mean()))[:, None, None] / 1000)

    def best(x, tt):
        v = []
        for ppm in c:
            p = (np.abs((turned(x, tt, ppm) * WIN) @ BEAM) ** 2).mean(0)
            v.append(((p / p.mean(1, keepdims=True)) ** 2).mean())
        return float(c[int(np.argmax(v))]), max(v) / v[len(c) // 2]

    if t[-1] - t[0] < 20:
        return H, 0.0
    ppm, gain = best(H, t)
    n = len(H) // 2
    if gain < 1.05 or any(abs(best(H[i], t[i])[0] - ppm) > 30 for i in (slice(0, n), slice(n, None))):
        return H, 0.0
    return turned(H, t, ppm), ppm


def spread(H, noise):
    """rms delay spread, ms: the middle one of 7 s stretches. Over longer ones the timing moves (the sender's clock, or another path
    becoming the strongest), which is not echo."""
    n = max(1, round(len(H) / 30))
    return float(np.nanmedian([echoes(x, noise)[1] for x in np.array_split(H, n)]))


def measure(z, tx, sym, min_s=20.0):
    """Every over of at least min_s: a dict of figures, with H."""
    at, q, res = np.round(sym[:, 0] * FS).astype(int), np.abs(sym[:, 1]), []
    cut = np.where(np.abs(np.diff(at) - 320) > 40)[0] + 1
    for a, b in zip(np.r_[0, cut], np.r_[cut, len(at)]):
        m = np.arange(b - a)
        if len(m) * 0.04 < max(min_s, 3.0):
            continue
        # librade's own timing moves about; the signal's does not: an even grid
        start = int(np.median(at[a:b] - 320 * m)) - LATENCY + 320 * m
        shift = 0
        for last in (False, True):
            s = start + shift
            ok = (s > 200) & (s + 500 < len(z))
            H, YY, f = channel(z, tx[a:b][ok], s[ok])
            t = s[ok][:len(H) * 6].reshape(-1, 6).mean(1) / FS
            H, ppm = creep(H, t)
            noise = np.maximum(YY - np.abs(H) ** 2, 0).mean((0, 2)) / 12
            ec = [echoes(H[:, k], noise[k]) for k in (0, 1)]
            if not last:                                        # again, with the first path of any weight at the start
                first = [d for e, _ in ec for d, p in e if p > 0.1]
                shift = int(round(8 * min(first))) if first else 0
        # noise: what is received beyond the signal and does not grow with it (the decoder's errors do)
        from scipy.optimize import nnls
        N = []
        for k in (0, 1):
            x, y = (np.abs(H[:, k]) ** 2).ravel(), np.maximum(YY[:, k] - np.abs(H[:, k]) ** 2, 0).ravel()
            N.append(max(nnls(np.stack([x / x.mean(), np.ones_like(x)], 1), y / y.mean())[0][1], 0.02) * y.mean())
        G = H / np.sqrt(N)[None, :, None]
        g = np.abs(G) ** 2
        R = np.einsum("tac,tbc->tab", G, np.conj(G))
        R = np.stack([np.convolve(R[:, i, j], np.ones(6) / 6)[:len(R)] for i in (0, 1) for j in (0, 1)], 1).reshape(-1, 2, 2)
        one = np.abs(np.einsum("ta,tac->tc", np.conj(np.linalg.eigh(R)[1][:, :, -1]), G)) ** 2
        W = G[:, 1] * np.conj(G[:, 0])
        db = lambda v: 10 * np.log10(np.maximum(v, 1e-12))
        down = lambda v: float(100 * np.mean(v < v.mean() / 10))
        ph = np.angle(W * np.conj(W.sum(1, keepdims=True)))
        ac = [np.mean([np.abs((H[l:, k] * np.conj(H[:-l, k])).sum()) / np.sqrt((np.abs(H[l:, k]) ** 2).sum() * (np.abs(H[:-l, k]) ** 2).sum())
                       for k in (0, 1)]) for l in range(1, min(42, len(H) - 2))]
        half = next((i for i, v in enumerate(ac) if v < ac[0] / 2), None)
        res.append(dict(start=float(t[0]), seconds=float(t[-1] - t[0] + STEP), symbol=float(q[a:b].mean()), foff=f, ppm=ppm,
                        echoes=[[(d - ec[k][0][0][0], p) for d, p in ec[k][0]] if ec[k][0] else [] for k in (0, 1)],
                        spread=[spread(H[:, k], noise[k]) for k in (0, 1)], ant2_db=float(db(g[:, 1].mean()) - db(g[:, 0].mean())),
                        phase=float(np.degrees(np.sqrt((np.abs(W) * ph ** 2).sum() / np.abs(W).sum()))),
                        fadecorr=float(np.corrcoef(db(g[:, 0]).ravel(), db(g[:, 1]).ravel())[0, 1]),
                        hold=None if half is None else (half + 1) * STEP, down=[down(g[:, 0]), down(g[:, 1]), down(one), down(g.sum(1))], H=H))
    return res


def taps(H):
    """A measured path for keeping: [T, 2, 14] taps TAP_MS apart, those not clear of the measuring noise set to 0, each antenna's mean power 1."""
    h = np.fft.ifft(H, axis=2)
    h = np.roll(h, LEAD - int((np.abs(h) ** 2).mean((0, 1)).argmax()), axis=2)
    p = (np.abs(h) ** 2).mean((0, 1))
    h = h * (p > 2.5 * np.sort(p)[:4].mean())
    if not np.abs(h).any():
        return None                                             # the echoes are all over the place: nothing stands clear
    return (h / np.sqrt((np.abs(h) ** 2).sum(2, keepdims=True).mean(0, keepdims=True))).astype(np.complex64)


def echo_class(spread):
    return "one path" if spread < 0.35 else "echoes" if spread < 1.2 else "long echoes"


# ----------------------------------------------------------------------------------------------------------- saved paths

def load(path):
    with np.load(path, allow_pickle=False) as z:
        meta = json.loads(str(z["meta"]))
        for i, m in enumerate(meta):
            m["h"] = np.zeros((z[f"h{i}"].shape[0], 2, 14), np.complex64)
            m["h"][:, :, m["taps"]] = z[f"h{i}"]
    return meta


def save(path, sets):
    meta, arr = [], {}
    for i, m in enumerate(sets):
        keep = [k for k in range(14) if np.abs(m["h"][:, :, k]).any()]
        arr[f"h{i}"] = m["h"][:, :, keep]
        meta.append({**{k: v for k, v in m.items() if k != "h"}, "taps": keep})
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    np.savez_compressed(path, meta=json.dumps(meta), **arr)


def apply(x, h, offset_s=0.0, flat=False):
    """x [n] at 8 kHz through a path from offset_s on: [n, 2]. flat: the same fading without echoes (one carrier's, given to all)."""
    n = len(x)
    T = (offset_s + np.arange(n) / FS) / STEP
    i = np.clip(T.astype(int), 0, len(h) - 2)
    u = np.clip(T - i, 0, 1)
    out = np.zeros((n, 2), complex)
    if flat:
        g = np.fft.fft(h, axis=2)[:, :, 6]
        g = g / np.sqrt((np.abs(g) ** 2).mean(0))
        return x[:, None] * (g[i] * (1 - u)[:, None] + g[i + 1] * u[:, None])
    X, f = np.fft.fft(x), np.fft.fftfreq(n, 1 / FS)
    for k in range(14):
        if np.abs(h[:, :, k]).any():
            late = np.fft.ifft(X * np.exp(-2j * np.pi * (f - FC[0]) * (k - LEAD) * TAP_MS / 1000))
            out += late[:, None] * (h[i, :, k] * (1 - u)[:, None] + h[i + 1, :, k] * u[:, None])
    return out


def one_weight(y):
    """The two antennas added with one weight, from about the last second, as a stand-in for Diversity Sum."""
    n, w, num, den, out = 800, 0j, 0j, 1e-9, []
    for i in range(0, len(y) - n + 1, n):
        a, b = y[i:i + n, 0], y[i:i + n, 1]
        out.append((a + np.conj(w) * b) / np.sqrt(1 + abs(w) ** 2))
        num, den = 0.9 * num + 0.1 * np.vdot(a, b), 0.9 * den + 0.1 * np.vdot(a, a).real
        w = num / den
        w *= min(1.0, 4.0 / max(abs(w), 1e-9))
    return np.concatenate(out).astype(np.complex64)


# --------------------------------------------------------------------------------------------------------------- commands

def line(m):
    e = "  ".join(f"ant {k + 1}: " + " ".join(f"{d:.1f}ms {100 * p:.0f}%" for d, p in m["echoes"][k]) for k in (0, 1))
    return (f"  {m['start']:5.0f} s {m['seconds']:4.0f} s  symbol {m['symbol']:.2f}  spread {np.mean(m['spread']):.2f} ms ({echo_class(np.mean(m['spread']))})  "
            f"holds {'>10' if m['hold'] is None else format(m['hold'], '.1f')} s  ant phase {m['phase']:.0f} deg  fades alike {m['fadecorr']:.2f}"
            + (f"  clock {m['ppm']:+.0f} ppm" if m["ppm"] else "") + "\n"
            f"        deep fade, % : ant 1 {m['down'][0]:.1f}  ant 2 {m['down'][1]:.1f}  one weight {m['down'][2]:.1f}  a weight per carrier {m['down'][3]:.1f}\n"
            f"        {e}")


def build():
    subprocess.run(["make", "-s", "-C", str(sv.T), "rade_v2_reencode", f"RADE_SRC_DIR={sv.SRC}", f"RADE_BLD_DIR={sv.BLD}"], check=True)


def cmd_measure(a):
    build()
    sets = load(a.save) if a.save and a.append and a.save.exists() else []
    for rec in a.files:
        rec = Path(rec)
        s, rate = sv.wav_float(rec)
        if s.shape[1] != 4:
            sys.exit(f"rade_paths.py: {rec}: want the _ears48.wav (4 channels)")
        name = rec.name.removesuffix("_ears48.wav")
        meta = rec.with_name(name + "_meta.txt")
        conj = "rade_effective_invert: 1" not in (meta.read_text() if meta.exists() else "")
        with tempfile.TemporaryDirectory(prefix="rade_paths.") as tmp:
            raw = Path(tmp) / "in.f32"
            s.astype("<f4").tofile(raw)
            tx, sym = reencode(raw, rate, conj, tmp)
        z = to_8k(s[:, 0::2] + 1j * s[:, 1::2], rate)
        got = measure(np.conj(z) if conj else z, tx, sym, a.min_s)
        print(f"{name}: {len(sym) * 0.04:.0f} s decoded, {len(got)} overs of {a.min_s:g} s or more")
        sets = [m for m in sets if m["recording"] != name]
        for m in got:
            print(line(m), flush=True)
            if m["symbol"] >= a.min_symbol:
                h = taps(m.pop("H"))
                if h is None:
                    print(f"        {m['start']:.0f} s not kept: its timing moves too much")
                else:
                    sets.append({**m, "recording": name, "h": h})
    if a.save:
        save(a.save, sets)
        print(f"{a.save}: {len(sets)} paths, {sum(m['seconds'] for m in sets) / 60:.0f} min, {a.save.stat().st_size / 1e6:.1f} MB")


def cmd_show(a):
    last = None
    for m in load(a.files[0]):
        if m["recording"] != last:
            last = m["recording"]
            print(last)
        print(line(m))


def cmd_check(a):
    """Known paths, simulated, on speech from rade_c's harness."""
    a.what, a.wavs, a.rade_c = "sim", None, a.rade_c.resolve()
    sv.in_venv(a, __file__)
    build()
    h, rng, bad = sv.harness(a), np.random.default_rng(3), 0
    with tempfile.TemporaryDirectory(prefix="rade_paths.") as tmp:
        iq = []
        for w in h.DEFAULT_WAVS[:5]:
            pcm, feat = Path(tmp) / "c.s16", Path(tmp) / "c.f32"
            h.wav_to_s16_16k(a.rade_c / w, pcm)
            h.extract_features(pcm, feat)
            iq.append(h.run_rade_tx_v2(feat))
        x = np.concatenate(iq)
        n, t = len(x), np.arange(len(x)) / FS

        def fade():
            g = np.fft.fft(rng.normal(size=(len(x) // 400 + 2, 2)) @ [1, 1j])
            g = np.fft.ifft(g * np.exp(-np.fft.fftfreq(len(g), 1 / 20) ** 2 / (2 * 0.3 ** 2)))
            return np.interp(t, np.arange(len(g)) / 20, g / np.sqrt((np.abs(g) ** 2).mean()))

        for want, snr in (([(0, 1.0)], 5), ([(0, 0.7), (1.5, 0.3)], 5), ([(0, 0.5), (1.3, 0.3), (2.6, 0.2)], 5), ([(0, 0.6), (4.0, 0.4)], 5),
                          ([(0, 1.0)], -1)):
            gains = [[fade() for _ in want] for _ in (0, 1)]
            s2 = (np.abs(x) ** 2).mean() * FS / 3000 * 10 ** (-snr / 10)
            z = np.stack([sum(np.sqrt(p) * g * np.roll(x, round(8 * d)) for (d, p), g in zip(want, gains[k]))
                          + np.sqrt(s2 / 2) * (rng.normal(size=(n, 2)) @ [1, 1j]) for k in (0, 1)], 1).astype(np.complex64)
            z.tofile(Path(tmp) / "z.iq")
            tx, sym = reencode(Path(tmp) / "z.iq", FS, False, tmp)
            got = measure(z, tx, sym, 10)
            print(f"sent {' '.join(f'{d:.1f}ms {100 * p:.0f}%' for d, p in want)}, {snr:+d} dB")
            if not got:
                print("   nothing decoded"); bad += 1
            for m in got:
                for k in (0, 1):
                    # the share each path really had while it was measured: the fades are random
                    i0, i1 = int(m["start"] * FS), int((m["start"] + m["seconds"]) * FS)
                    true = np.array([p * (np.abs(g[i0:i1]) ** 2).mean() for (_, p), g in zip(want, gains[k])])
                    true /= true.sum()
                    e = m["echoes"][k]
                    base = min((d for d, p in e if p > 0.08), default=0.0) - 0.0
                    ok = True
                    for (d, _), p in zip(want, true):
                        near = [(x0 - base, y) for x0, y in e if abs(x0 - base - d) <= 0.6]
                        ok &= bool(near) and abs(sum(y for _, y in near) - p) <= 0.15 if p > 0.08 else True
                    ok &= sum(y for x0, y in e if all(abs(x0 - base - d) > 0.6 for d, _ in want)) <= 0.10
                    bad += not ok
                    print(f"   {'ok  ' if ok else 'FAIL'} ant {k + 1}: {' '.join(f'{d - base:.1f}ms {100 * p:.0f}%' for d, p in e)}"
                          f"   (had {' '.join(f'{100 * p:.0f}%' for p in true)})")
    print("PASS" if not bad else f"{bad} failed")
    return bool(bad)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["measure", "show", "check"])
    ap.add_argument("files", nargs="*")
    ap.add_argument("--save", type=Path, help="keep the paths here (.npz)")
    ap.add_argument("--append", action="store_true", help="add to --save; a recording already in it is replaced")
    ap.add_argument("--min-s", type=float, default=20.0, help="shortest over")
    ap.add_argument("--min-symbol", type=float, default=0.8, help="overs decoded worse than this are not kept")
    ap.add_argument("--rade-c", type=Path, default=sv.default_rade_c())
    a = ap.parse_args()
    if a.what != "check" and not a.files:
        ap.error(f"{a.what} needs files")
    sys.exit({"measure": cmd_measure, "show": cmd_show, "check": cmd_check}[a.what](a))


if __name__ == "__main__":
    main()

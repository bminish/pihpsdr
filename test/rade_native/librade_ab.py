#!/usr/bin/env python3
"""librade_ab.py - decode every RADE capture with two builds of rade_decode_iq
(one per librade) and compare what comes out, for a rade_c update.

  librade_ab.py DEC_A DEC_B [--caps DIR] [--out DIR] [--jobs N]

DEC_A / DEC_B are rade_decode_iq binaries linked against the two librades
(make rade_decode_iq RADE_SRC_DIR=... RADE_BLD_DIR=..., then copy it aside;
each finds its own librade through its rpath). A capture (_rx48.wav, what WDSP
delivered) is turned into the decoder's input exactly as filter_study.py does:
conjugated unless the engine inverted it, 48 -> 8 kHz, scaled. V1 or V2 from
the capture's meta.

Per capture, and summed: the seconds in sync, the mean SNR while in sync,
the end-of-over callsigns found, and the decoded features. Features are
compared frame by frame where both builds were in sync: bit-identical, or
the mean squared difference relative to the features' own power.
"""
import argparse, glob, os, re, subprocess, sys, tempfile
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

HERE = os.path.dirname(os.path.abspath(__file__))
NB_FEATURES = 36   # rade_tx's feature layout (rade_api.h)


def to_iq(rx48, meta):
    inv = int(re.search(r"rade_effective_invert: (\d)", meta).group(1))
    fs, d = wavfile.read(rx48)
    z = d[:, 0].astype(np.float64) + 1j * d[:, 1].astype(np.float64)
    if not inv:
        z = np.conj(z)
    z = resample_poly(z, 1, fs // 8000)
    n = len(z) // 8000 * 8000
    if n == 0:
        return None
    rms = np.sqrt(np.percentile(np.abs(z[:n].reshape(-1, 8000)) ** 2, 75, axis=1).mean())
    z = z / (rms + 1e-12) * 0.9
    return np.stack([z.real, z.imag], 1).astype(np.float32)


def decode(dec, iq, v2, tmp, tag):
    base = os.path.join(tmp, tag)
    iq.tofile(base + ".iq")
    subprocess.run([dec] + (["--v2"] if v2 else []) + [base + ".iq", base + ".csv", base + ".ev", base + ".feat",
                   base + ".wav"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    rows = np.atleast_1d(np.genfromtxt(base + ".csv", delimiter=",", names=True))
    calls = [l.split()[2] for l in open(base + ".ev") if l.startswith("eoo") and len(l.split()) > 2]
    feat = np.fromfile(base + ".feat", dtype=np.float32)
    return rows, calls, feat


def one(job):
    rx48, dec_a, dec_b = job
    stem = os.path.basename(rx48)[: -len("_rx48.wav")]
    meta = open(rx48[: -len("_rx48.wav")] + "_meta.txt").read()
    v2 = "rade_waveform: V2" in meta
    iq = to_iq(rx48, meta)
    if iq is None:
        return stem, v2, None
    with tempfile.TemporaryDirectory() as tmp:
        a = decode(dec_a, iq, v2, tmp, "a")
        b = decode(dec_b, iq, v2, tmp, "b")
    out = {}
    for k, (rows, calls, feat) in (("a", a), ("b", b)):
        r = rows
        sync = r["sync"] > 0
        dt = np.diff(np.concatenate([[0.0], r["t_sec"]]))
        out[k] = dict(sync_s=float(dt[sync].sum()), snr=float(np.mean(r["snr_db"][sync])) if sync.any() else float("nan"),
                      calls=calls, feat=feat)
    fa, fb = out["a"]["feat"], out["b"]["feat"]
    n = min(len(fa), len(fb)) // NB_FEATURES * NB_FEATURES
    if n == 0:
        same, rel = len(fa) == len(fb), float("nan")
    else:
        same = len(fa) == len(fb) and np.array_equal(fa, fb)
        x, y = fa[:n].reshape(-1, NB_FEATURES), fb[:n].reshape(-1, NB_FEATURES)
        rel = float(np.mean((x - y) ** 2) / (np.mean(x ** 2) + 1e-20))
    for k in out:
        del out[k]["feat"]
    out["feat_identical"], out["feat_rel_mse"], out["frames"] = bool(same), rel, (len(fa) // NB_FEATURES, len(fb) // NB_FEATURES)
    return stem, v2, out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dec_a")
    ap.add_argument("dec_b")
    ap.add_argument("--caps", default=os.path.join(HERE, "..", "..", "rade-captures"))
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    a = ap.parse_args()
    caps = sorted(glob.glob(os.path.join(a.caps, "*_rx48.wav")))
    print("%d captures, A = %s, B = %s" % (len(caps), a.dec_a, a.dec_b))
    tot = {"V1": [0, 0.0, 0.0, 0, 0, 0, 0], "V2": [0, 0.0, 0.0, 0, 0, 0, 0]}   # n, syncA, syncB, callsA, callsB, identical, call diffs
    worst = []
    print("%-44s %3s %8s %8s %6s %6s %5s %5s %s" % ("capture", "wf", "syncA s", "syncB s", "snrA", "snrB", "eooA", "eooB", "features"))
    with ProcessPoolExecutor(a.jobs) as ex:
        for stem, v2, o in ex.map(one, [(c, os.path.abspath(a.dec_a), os.path.abspath(a.dec_b)) for c in caps]):
            wf = "V2" if v2 else "V1"
            if o is None:
                print("%-44s %3s  (shorter than 1 s, skipped)" % (stem, wf))
                continue
            A, B = o["a"], o["b"]
            t = tot[wf]
            t[0] += 1; t[1] += A["sync_s"]; t[2] += B["sync_s"]; t[3] += len(A["calls"]); t[4] += len(B["calls"])
            t[5] += o["feat_identical"]; t[6] += A["calls"] != B["calls"]
            fdesc = "identical" if o["feat_identical"] else "rel MSE %.2e, frames %d/%d" % (o["feat_rel_mse"], *o["frames"])
            worst.append((abs(A["sync_s"] - B["sync_s"]), stem))
            print("%-44s %3s %8.1f %8.1f %6.1f %6.1f %5d %5d %s%s" % (stem, wf, A["sync_s"], B["sync_s"], A["snr"], B["snr"],
                  len(A["calls"]), len(B["calls"]), fdesc, "  CALLS DIFFER" if A["calls"] != B["calls"] else ""))
    print()
    for wf, t in tot.items():
        if t[0]:
            print("%s: %d captures; in sync A %.1f s, B %.1f s (%+.1f s); EOO callsigns A %d, B %d (%d captures differ); "
                  "features identical on %d" % (wf, t[0], t[1], t[2], t[2] - t[1], t[3], t[4], t[6], t[5]))
    worst.sort(reverse=True)
    print("largest sync-time differences:", ", ".join("%s %.1f s" % (s, d) for d, s in worst[:5]))


if __name__ == "__main__":
    sys.exit(main())

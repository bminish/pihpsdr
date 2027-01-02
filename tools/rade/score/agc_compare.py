#!/usr/bin/env python3
"""Linked or separate AGCs, and antennas of unequal gain, ahead of the two-antenna RADE V2 decoder (docs/rade/agc-link.md).

  agc_compare.py sim [--wavs ...] [--jobs N]          voices through the measured paths: ESTOI and feature loss, less those of "link"
  agc_compare.py air RECORDING[@FROM-TO] ...          _ears48.wav or .divc, FROM-TO in s: data symbols right less wrong, less those of "link"

Every setting gets the same samples. The AGC is WDSP's own code with piHPSDR's settings; levels are set so that it is regulating on both
antennas, unless a name starts with "fix" (no AGC). -10, -20, +10: antenna 2's gain in dB before the AGC. C...: librade with one gain for
both antennas, which the real one does not have. The AGC delays the signal by 8 ms, which shifts the symbol windows of "air": there compare
the settings with an AGC only with each other, and those without only with "fix".
Needs librade from build_rade_div.sh, wdsp/libwdsp.a and rade_c's training environment, as score_v2.py does. Writes to captures/rade-score/agc.
"""
import argparse, csv, os, re, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

os.environ.setdefault("OMP_NUM_THREADS", "1")
sys.path.insert(0, str(Path(__file__).resolve().parent))
import score_v2 as sv

OUT = sv.ROOT / "captures" / "rade-score" / "agc"
PATHS = [sv.ROOT / "tools/rade/score/paths" / f"{f}.npz" for f in ("hf-20270101", "hf-20270101-night")]


def setting(name, mode, g2=0, decay=250, hang=0, shared=0):
    return f"{name}:{mode}:110:{decay}:{hang}:0:{g2}:{shared}"


SETTINGS = [setting("fix", "none"), setting("fix-10", "none", -10), setting("fix-20", "none", -20), setting("fix-30", "none", -30),
            setting("link", "link"), setting("link-10", "link", -10), setting("link-20", "link", -20), setting("link+10", "link", 10),
            setting("sep", "sep"), setting("sep-20", "sep", -20),
            setting("linkfast", "link", decay=50), setting("sepfast", "sep", decay=50),
            setting("linkslow", "link", decay=500, hang=1000), setting("sepslow", "sep", decay=500, hang=1000),
            setting("Cfix", "none", shared=1), setting("Clink", "link", shared=1), setting("Clink-10", "link", -10, shared=1)]
SCENES = {"equal": (1, 0), "antenna 2 -8 dB": (3, -8), "static crashes": (4, 0)}      # SNR in 3 kHz, antenna 2 against it


def build():
    """Compiled in OUT. rade_rx_v2.c is librade's with one addition, the shared gain, off unless a setting asks for it."""
    OUT.mkdir(parents=True, exist_ok=True)
    t = (sv.SRC / "src" / "rade_rx_v2.c").read_text()
    mark = "    rx->gain  = gain1;\n    rx->gain2 = gain2;\n"
    if t.count(mark) != 1:
        sys.exit("agc_compare.py: rade_rx_v2.c is not as expected; the shared gain does not go in")
    t = "int rade_shared_gain = 0;\n" + t.replace(mark, """    if (rade_shared_gain) {
        float pm = 0.5f * (rx->agc_power + rx->agc_power2), g = rx->agc_target / (sqrtf(pm) + 1e-6f);
        gain1 = gain2 = g < 0.1f ? 0.1f : g > 10.0f ? 10.0f : g;
    }
""" + mark)
    (OUT / "rade_rx_v2_mod.c").write_text(t)
    o = sv.BLD / "build_opus-prefix" / "src" / "build_opus"
    here, r = Path(__file__).resolve().parent, sv.ROOT
    inc = [f"-I{x}" for x in (sv.SRC / "src", o, o / "include", o / "celt", o / "dnn", r / "src")]
    cc = ["gcc", "-w", "-std=gnu11"]
    for args in (["-O3", "-DNDEBUG", "-DIS_BUILDING_RADE_API=1", *inc, "-c", OUT / "rade_rx_v2_mod.c", "-o", OUT / "rx.o"],
                 ["-O2", f"-I{r / 'wdsp'}", "-c", here / "agc_compare_wdsp.c", "-o", OUT / "agc.o"],
                 ["-O2", *inc, "-c", here / "agc_compare.c", "-o", OUT / "main.o"],
                 ["-O2", *inc, "-c", r / "src" / "rade_pair.c", "-o", OUT / "pair.o"],
                 ["-o", OUT / "agc_compare", *(OUT / f"{x}.o" for x in ("main", "agc", "rx", "pair")), r / "wdsp" / "libwdsp.a",
                  sv.BLD / "src" / "librade_internal.a", o / ".libs" / "libopus.a", "-lfftw3", "-lfftw3f", "-lm", "-lpthread", "-ldl"]):
        subprocess.run([*cc, *args], check=True)


def run(z, tag, conj):
    """z [n, 2] at 48 kHz through every setting: {name: (seconds in sync, seconds of input, frames)}; the files are left for the caller."""
    z.tofile(f"{tag}.raw")
    r = subprocess.run([str(OUT / "agc_compare"), f"{tag}.raw", str(tag), str(conj), *SETTINGS], capture_output=True, text=True)
    os.unlink(f"{tag}.raw")
    if r.returncode:
        raise RuntimeError(f"agc_compare {tag}: {r.stderr[-500:]}")
    return {n: (float(a), float(b), int(c)) for n, a, b, c in (x.split()[:4] for x in r.stdout.splitlines())}


def clear(tag, names):
    for n in names:
        for e in ("f32", "s16", "sym"):
            os.unlink(f"{tag}.{n}.{e}")


def level(y):
    """Mean power -40 dB: with 110 dB of gain to hand the AGC regulates, also 30 dB below that."""
    import numpy as np
    return y * 0.01 / np.sqrt((abs(y) ** 2).mean())


def interval(d, rng, groups=None):
    """Mean of d and its 95 % bootstrap interval; groups: a list of arrays (one per recording) to draw whole."""
    import numpy as np
    if groups is None:
        return d.mean(), *np.percentile(d[rng.integers(0, len(d), (4000, len(d)))].mean(1), [2.5, 97.5])
    s, n = np.array([g.sum() for g in groups]), np.array([len(g) for g in groups])
    ix = rng.integers(0, len(groups), (4000, len(groups)))
    return s.sum() / n.sum(), *np.percentile(s[ix].sum(1) / n[ix].sum(1), [2.5, 97.5])


# ------------------------------------------------------------------------------------------------------------------- sim

def prepare(job):
    import numpy as np
    a, w = job
    h, st = sv.harness(a), Path(w).stem
    pcm, ft = OUT / f"{st}.clean.s16", OUT / f"{st}.clean.f32"
    h.wav_to_s16_16k(a.rade_c / w, pcm)
    h.extract_features(pcm, ft)
    np.save(OUT / f"{st}.npy", np.concatenate([np.zeros(8000, np.complex64), h.run_rade_tx_v2(ft), np.zeros(4000, np.complex64)]))
    return st


def trial(job):
    import numpy as np
    from scipy.signal import firwin, lfilter, resample_poly
    import rade_paths as rp
    a, st, k, scene = job
    h = sv.harness(a)
    p = [q for f in PATHS for q in rp.load(f)][k]
    rng = np.random.default_rng([k, sum(map(ord, st)), list(SCENES).index(scene)])
    x = np.load(OUT / f"{st}.npy").astype(complex)
    x /= np.sqrt((abs(x[8000:-4000]) ** 2).mean())
    y = rp.apply(x, p["h"], rng.uniform(0, max(0.0, p["seconds"] - len(x) / 8000)))
    snr, off = SCENES[scene]
    y[:, 1] *= 10 ** (off / 20)
    s = np.sqrt(8000 / 3000 * 10 ** (-snr / 10) / 2)
    y += s * (rng.standard_normal((len(x), 2, 2)) @ [1, 1j])
    if scene == "static crashes":           # two a second, 5 to 40 ms, 10 to 25 dB over the noise, on both antennas at different strengths
        for t in rng.uniform(0, len(x), len(x) // 4000).astype(int):
            n = min(int(rng.uniform(40, 320)), len(x) - t)
            q = (rng.standard_normal((n, 2)) @ [1, 1j]) * np.exp(-3 * np.arange(n) / n) * s * 10 ** (rng.uniform(10, 25) / 20)
            for ant in (0, 1):
                y[t:t + n, ant] += q * rng.uniform(0.3, 1.5) * np.exp(2j * np.pi * rng.uniform())
    bp = firwin(129, 500, fs=8000) * np.exp(2j * np.pi * 1500 * np.arange(129) / 8000)              # the passband ahead of the AGC
    y = level(lfilter(bp, 1, y, axis=0))
    tag = OUT / f"{st}_{k}_{list(SCENES).index(scene)}"
    res = run(resample_poly(y, 6, 1, axis=0).astype(np.complex64), tag, 0)
    clean = sv.speech(OUT / f"{st}.clean.s16")
    out = {n: (h.compute_aligned_estoi(clean, sv.speech(f"{tag}.{n}.s16")),
               float(h.compute_aligned_feature_loss(OUT / f"{st}.clean.f32", Path(f"{tag}.{n}.f32"))[0]), v[0] / v[1]) for n, v in res.items()}
    clear(tag, res)
    return scene, out


def sim(a):
    import numpy as np
    import rade_paths as rp
    n = sum(len(rp.load(f)) for f in PATHS)
    with ProcessPoolExecutor(a.jobs) as ex:
        voices = list(ex.map(prepare, [(a, w) for w in a.wavs]))
        rows = list(ex.map(trial, [(a, v, k, s) for s in SCENES for k in range(n) for v in voices], chunksize=4))
    rng = np.random.default_rng(1)
    for s in SCENES:
        o = [r for t, r in rows if t == s]
        print(f"\n{s}: {len(o)} trials\n  {'setting':<10}{'ESTOI':>7}   less link [95 %]              {'loss':>6}   less link [95 %]              sync %")
        for name in o[0]:
            t = ""
            for m, (w, f) in enumerate(((7, 3), (6, 3))):
                v = np.array([r[name][m] for r in o])
                d = v - np.array([r["link"][m] for r in o])
                t += f"{np.nanmean(v):{w}.{f}f}   {'%+.4f [%+.4f, %+.4f]' % interval(d[np.isfinite(d)], rng)}   "
            print(f"  {name:<10}{t} {100 * np.mean([r[name][2] for r in o]):5.1f}")


# ------------------------------------------------------------------------------------------------------------------- air

def call_bits(day):
    """The bit streams of every V2 callsign logged that day."""
    from ctypes import CDLL, byref, c_float, create_string_buffer
    import numpy as np
    so = OUT / "text.so"
    lib = CDLL(str(so))
    lib.rade_v2_text_next.restype = c_float
    with open(sv.ROOT / "rade-captures" / "rade-calls.csv") as f:
        calls = {r["callsign"] for r in csv.DictReader(f) if r["utc"].startswith(day) and r["waveform"] == "V2"}
    out = []
    for c in sorted(calls):
        t = create_string_buffer(4096)                  # a rade_v2_text_t, with room to spare
        n = lib.rade_v2_text_init(byref(t), c.encode())
        if n:
            out.append(np.array([1 if lib.rade_v2_text_next(byref(t)) > 0 else -1 for _ in range(112 * n)]))
    return out


def one(job):
    import numpy as np
    from scipy.signal import firwin, lfilter, resample_poly
    i, spec = job
    path, _, part = spec.partition("@")
    path = Path(path)
    a, b = (float(v) for v in part.split("-")) if part else (0.0, None)
    day = re.search(r"(20\d\d)(\d\d)(\d\d)-", path.name)
    if path.suffix == ".divc":
        sys.path.insert(0, str(sv.ROOT / "test" / "diversity" / "devtools" / "py"))
        import cp_probe, divc
        f, _h = divc.open_divc(path)
        inv = divc.block_meta(f.read(208))["filter_high"] < 0
        f.close()
        x, y, rate, off = cp_probe.load(path)
        z = np.stack([x, y], 1) * np.exp(2j * np.pi * off * np.arange(len(x)) / rate)[:, None]
        # the samples are inverted against RF: a USB passband is at negative frequencies
        bp = firwin(513, 500, fs=48000) * np.exp(2j * np.pi * (1500 if inv else -1500) * np.arange(513) / 48000)
        z, conj = lfilter(bp, 1, resample_poly(z, 1, rate // 48000, axis=0), axis=0), 0 if inv else 1
    else:
        s, rate = sv.wav_float(path)
        if s.shape[1] != 4:
            sys.exit(f"agc_compare.py: {path}: want the _ears48.wav (4 channels)")
        z = np.stack([s[:, 0] + 1j * s[:, 1], s[:, 2] + 1j * s[:, 3]], 1)
        meta = path.with_name(path.name.replace("_ears48.wav", "_meta.txt"))
        conj = 0 if meta.exists() and "rade_effective_invert: 1" in meta.read_text() else 1
    z = z[int(a * 48000):int(b * 48000) if b else None]
    pw = (abs(z) ** 2).mean(0)
    tag = OUT / f"air{i}"
    res = run(level(z).astype(np.complex64), tag, conj)
    sym = {n: np.fromfile(f"{tag}.{n}.sym", "<f4").reshape(-1, 2) for n in res}
    clear(tag, res)
    bits = call_bits("-".join(day.groups())) if day else []
    wins = {n: [] for n in res}
    # windows of 4.5 s on one clock: the call and the place in it are settled by all settings together, then each is scored with them
    for w in range(0, int(res["fix"][1] * 25) - 112, 112):
        fold = {}
        for n, s in sym.items():
            at = np.rint(s[:, 0] * 25).astype(int) - w
            m = (at >= 0) & (at < 112)
            fold[n] = np.zeros(112)
            fold[n][at[m]] = np.sign(s[m, 1])
        both = sum(fold.values())
        best = max(((float(both @ np.resize(np.roll(t, -k), 112)), j, k) for j, t in enumerate(bits) for k in range(len(t))), default=(0, 0, 0))
        if best[0] < 0.45 * 112 * len(fold):
            continue                                    # no known call here
        want = np.resize(np.roll(bits[best[1]], -best[2]), 112)
        for n, g in fold.items():
            wins[n].append(max(np.roll(g, d) @ want for d in (-1, 0, 1)) / 112)
    return 10 * np.log10(pw[1] / pw[0]), res, {n: np.array(v) for n, v in wins.items()}


def air(a):
    import numpy as np
    subprocess.run(["gcc", "-O2", "-shared", "-fPIC", "-w", f"-I{sv.ROOT / 'src'}", f"-I{sv.BLD}/build_opus-prefix/src/build_opus", "-o", OUT / "text.so",
                    sv.ROOT / "src" / "rade_v2_text.c", "-lm"], check=True)
    with ProcessPoolExecutor(a.jobs) as ex:
        rows = list(ex.map(one, enumerate(a.files)))
    print(f"{len(rows)} recordings; antenna 2 less antenna 1, dB: {' '.join(f'{r[0]:+.0f}' for r in rows)}")
    print(f"  {'setting':<10}{'sync s':>8}{'of s':>7}{'frames':>8}{'data':>7}   less link (fix: less fix) [95 %]")
    rng = np.random.default_rng(1)
    scored = [r[2] for r in rows if len(r[2]["fix"])]
    for n in rows[0][1]:
        t = ""
        if scored:
            ref = "fix" if n.startswith(("fix", "Cfix")) else "link"
            t = f"{np.concatenate([w[n] for w in scored]).mean():7.3f}   {'%+.4f [%+.4f, %+.4f]' % interval(None, rng, [w[n] - w[ref] for w in scored])}"
        print(f"  {n:<10}{sum(r[1][n][0] for r in rows):8.1f}{sum(r[1][n][1] for r in rows):7.0f}{sum(r[1][n][2] for r in rows):8d}{t}")
    print(f"  {sum(len(w['fix']) for w in scored)} windows of 4.5 s with a known callsign")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["sim", "air"])
    ap.add_argument("files", nargs="*")
    ap.add_argument("--rade-c", type=Path, default=sv.default_rade_c())
    ap.add_argument("--wavs", nargs="+", default=["wav/brian_g8sez.wav", "wav/w0atn_phyllis.wav"], help="clean speech, relative to rade_c")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) * 2 // 5))
    a = ap.parse_args()
    a.rade_c = a.rade_c.resolve()
    if a.what == "air" and not a.files:
        ap.error("air needs recordings")
    sv.in_venv(a, __file__)
    build()
    (sim if a.what == "sim" else air)(a)


if __name__ == "__main__":
    main()

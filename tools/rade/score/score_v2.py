#!/usr/bin/env python3
"""Score the RADE V2 decoders against each other: old, PR #50, the two-antenna one and any training run.

  score_v2.py sim [--snrs -4 -2 0] [--seeds 0 1] [--gain2 DB] [--ant2-snr-offset DB] [--dual NAME=CKPT.pth ...]
  score_v2.py sim --paths SET.npz [--flat]                the same through paths measured off the air (rade_paths.py)
  score_v2.py air RECORDING... [--level linked|equal] [--dual NAME=CKPT.pth ...]
  score_v2.py weights NAME=CKPT.pth ...            only export and compile

sim   Speech through rade_c's own simulated two-antenna channel (diversity/channel_2mhz_700km.py), so there is a reference:
      word error rate (Whisper), ESTOI and feature loss, computed by the functions of rade_c's diversity/eval_harness.py.
      Every decoder gets the same signals; "vs" is the paired difference in WER to --ref with its 95 % bootstrap interval.
      A trial that never decodes counts as WER 1 and is left out of the feature loss, so read the loss beside the sync column.
      --paths: every voice through every path of the set, from a place in it that depends on --seeds; tables by how much echo there was.
      comb.* is then the two antennas added with one weight, a stand-in for Diversity Sum. --flat: the same fading without the echoes.
      --gain2 puts one antenna up by that many dB, signal and noise alike: a gain difference nobody has matched.
air   Recordings off the air: _ears48.wav from the RADE window's Capture (with its _comb8.wav if there), or a .divc.
      A raw recording has had no AGC: --level equal evens the
      antennas as two slow AGCs would. No reference exists: seconds in sync, frames decoded, callsign, and how sure Whisper is of what it hears (mean log
      probability, nearer 0 is better; words). Those are hints. The speech is written beside the table to listen to.

--dual NAME=CKPT.pth    a two-antenna checkpoint of rade_c's diversity/train_diversity.py (or an exported rade_dec_v2_div_data.c)
--single NAME=FILE.c    a one-antenna decoder as rade_c ships it (rade_dec_v2_data.c)
dual.built is what librade was built with. Needs librade from tools/rade/build_rade_div.sh, and rade_c's training
environment (build/venv, build/radae, build/cmake_build) in --rade-c, which is only read.
"""
import argparse, hashlib, json, os, subprocess, sys, wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
T = ROOT / "test" / "rade_native"
COMPARE = T / "rade_v2_compare"
SRC = Path(os.environ.get("RADE_SRC_DIR", ROOT / "third_party" / "rade_c-src"))
BLD = Path(os.environ.get("RADE_BLD_DIR", ROOT / "third_party" / "rade_c-build"))


def default_rade_c():
    return Path(os.environ.get("RADE_DIV_REPO", ROOT.parent / "rade_c"))


def parse_args():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["sim", "air", "weights"])
    ap.add_argument("files", nargs="*")
    ap.add_argument("--rade-c", type=Path, default=default_rade_c())
    ap.add_argument("--dual", action="append", default=[], metavar="NAME=CKPT")
    ap.add_argument("--single", action="append", default=[], metavar="NAME=FILE.c")
    ap.add_argument("--out", type=Path, default=ROOT / "captures" / "rade-score", help="speech, weights and results.json")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) * 2 // 5), help="processes, each with two threads")
    ap.add_argument("--whisper", default="base.en")
    ap.add_argument("--level", choices=["linked", "equal"], default="linked")
    ap.add_argument("--snrs", nargs="+", type=float, default=[-4.0, -2.0, 0.0])
    ap.add_argument("--seeds", nargs="+", type=int, default=[0])
    ap.add_argument("--wavs", nargs="+", help="clean speech, relative to rade_c (default: its harness's eight)")
    ap.add_argument("--gain2", type=float, default=0.0)
    ap.add_argument("--ant2-snr-offset", type=float, default=0.0)
    ap.add_argument("--paths", type=Path, help="sim: a set saved by rade_paths.py")
    ap.add_argument("--flat", action="store_true", help="with --paths: no echoes, the fading only")
    ap.add_argument("--ref", default="best.pr50", help="what 'vs' compares with")
    a = ap.parse_args()
    a.rade_c, a.out = a.rade_c.resolve(), a.out.resolve()
    return a


def in_venv(a, script=__file__):
    """The training environment has torch, whisper and the rest: carry on in it."""
    py = a.rade_c / "build" / "venv" / "bin" / "python"
    if not py.exists():
        sys.exit(f"score_v2.py: {py} not found (rade_c's training environment; --rade-c)")
    if Path(sys.prefix) != a.rade_c / "build" / "venv":
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", OMP_NUM_THREADS="2", TOKENIZERS_PARALLELISM="false")
        os.execve(py, [str(py), str(Path(script).resolve())] + sys.argv[1:], env)


def build_weights(a, spec, dual):
    """NAME=FILE -> NAME=FILE.so for rade_v2_compare. Kept by content, so a run is exported once."""
    name, _, path = spec.partition("=")
    path = Path(path).resolve()
    if not name or not name.replace("_", "").replace("-", "").isalnum() or not path.is_file():
        sys.exit(f"score_v2.py: '{spec}': want NAME=FILE, NAME of letters, digits, - and _")
    d = a.out / "weights" / hashlib.sha256(path.read_bytes()).hexdigest()[:16]
    so = d / "weights.so"
    if not so.exists():
        d.mkdir(parents=True, exist_ok=True)
        c = path
        if path.suffix != ".c":
            if not dual:
                sys.exit(f"score_v2.py: {path}: rade_c has no exporter for one-antenna checkpoints; give the exported .c")
            r = subprocess.run([sys.executable, a.rade_c / "diversity" / "export_diversity_weights.py", path, d], cwd=d,
                               capture_output=True, text=True)
            c = d / "rade_dec_v2_div_data.c"
            if r.returncode or not c.exists():
                sys.exit(f"score_v2.py: exporting {path} failed:\n{r.stderr[-2000:]}")
        o = BLD / "build_opus-prefix" / "src" / "build_opus"
        inc = [f"-I{x}" for x in (c.parent, o, o / "include", o / "celt", o / "dnn", SRC / "src")]
        tmp = d / "part.so"
        subprocess.run(["cc", "-O1", "-shared", "-fPIC", "-Wno-cpp", "-Wl,-z,lazy", *inc, "-o", tmp, c], check=True)
        tmp.rename(so)
    (d / "from.txt").write_text(f"{name} {path}\n")
    return f"{name}={so}"


def decode(raw, rate, stem, a, runs, comb=None, extra=()):
    cmd = [str(COMPARE), str(raw), str(rate), str(stem), "--level", a.level, *extra, *runs]
    if comb:
        cmd += ["--comb", str(comb)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError(f"rade_v2_compare {raw}: {r.stderr[-500:]}")
    res = {}
    for line in r.stdout.splitlines():
        n, sync, total, frames, snr, call = line.split(None, 5)
        res[n] = dict(sync=float(sync), total=float(total), frames=int(frames), snr=float(snr), call=call)
    return res


_stt = None


def whisper(a):
    """The model, its sampling started afresh: the same speech gets the same words every time."""
    global _stt
    import ctranslate2
    if _stt is None:
        from faster_whisper import WhisperModel
        _stt = WhisperModel(a.whisper, device="cpu", compute_type="int8", cpu_threads=2)
    ctranslate2.set_random_seed(1)
    return _stt


def speech(path):
    import numpy as np
    return np.fromfile(path, dtype=np.int16).astype(np.float32) / 32768.0


def write_wav(path, s16):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000)
        w.writeframes(Path(s16).read_bytes())


def harness(a):
    sys.path.insert(0, str(a.rade_c / "diversity"))
    import eval_harness
    return eval_harness


# --------------------------------------------------------------------------------------------------------------- simulated

def sim_prepare(job):
    import numpy as np
    a, rel = job
    h = harness(a)
    d = a.out / "sim"
    stem = Path(rel).stem
    pcm, feat = d / f"{stem}.clean.s16", d / f"{stem}.clean.f32"
    clean = h.wav_to_s16_16k(a.rade_c / rel, pcm)
    h.extract_features(pcm, feat)
    iq = np.concatenate([np.zeros(8000, np.complex64), h.run_rade_tx_v2(feat), np.zeros(4000, np.complex64)])
    np.save(d / f"{stem}.iq.npy", iq)
    return stem, h.transcribe(whisper(a), clean)


def sim_trial(job):
    import numpy as np
    a, runs, stem, ref, snr, seed = job
    h = harness(a)
    d = a.out / "sim"
    # the seeds of eval_harness.py, so the channels are the ones its results were made with
    s = seed * 1000 + sum((i + 1) * ord(c) for i, c in enumerate(stem)) % 997
    x, y, _ = h.apply_channel(np.load(d / f"{stem}.iq.npy"), snr_3k_db=snr, seed=s, snr_offset_ant2_db=a.ant2_snr_offset)
    n = min(len(x), len(y))
    raw = np.empty((n, 2), np.complex64)
    raw[:, 0], raw[:, 1] = x[:n], y[:n] * 10 ** (a.gain2 / 20)
    tag = d / f"{stem}_{snr:+g}dB_{seed}"
    raw.tofile(f"{tag}.iq")
    out = judge(a, h, tag, ref, decode(f"{tag}.iq", 8000, tag, a, runs), d / stem)
    return dict(wav=stem, snr=snr, seed=seed, scores=out)


def judge(a, h, tag, ref, res, src):
    """What each decoder made of it, against the clean speech src."""
    import numpy as np
    clean = speech(f"{src}.clean.s16")
    out = {}
    for name, r in res.items():
        f, pcm = Path(f"{tag}.{name}.f32"), Path(f"{tag}.{name}.s16")
        wer = estoi = None
        if r["frames"]:
            audio = speech(pcm)
            wer, estoi = h.compute_wer(ref, h.transcribe(whisper(a), audio)), h.compute_aligned_estoi(clean, audio)
            write_wav(f"{tag}.{name}.wav", pcm)
        loss = h.compute_aligned_feature_loss(Path(f"{src}.clean.f32"), f)[0]
        out[name] = dict(wer=1.0 if wer is None else wer, estoi=estoi or 0.0, loss=float(loss), sync=r["sync"] / r["total"])
        for e in ("f32", "s16", "sym"):
            Path(f"{tag}.{name}.{e}").unlink()
    Path(f"{tag}.iq").unlink()
    for w in sorted({k.split(".", 1)[1] for k in out if k.startswith("ant")}):          # the better antenna, known afterwards
        p, q = out[f"ant1.{w}"], out[f"ant2.{w}"]
        ls = [v["loss"] for v in (p, q) if np.isfinite(v["loss"])]
        out[f"best.{w}"] = dict(wer=min(p["wer"], q["wer"]), estoi=max(p["estoi"], q["estoi"]),
                                loss=min(ls) if ls else float("nan"), sync=max(p["sync"], q["sync"]))
    return out


_paths = None


def path_trial(job):
    import numpy as np
    global _paths
    a, runs, stem, ref, snr, seed, k = job
    import rade_paths as rp
    if _paths is None:
        _paths = rp.load(a.paths)
    h, p, d = harness(a), _paths[k], a.out / "sim"
    rng = np.random.default_rng([seed, k, sum((i + 1) * ord(c) for i, c in enumerate(stem))])
    x = np.load(d / f"{stem}.iq.npy").astype(complex)
    x /= np.sqrt((np.abs(x[8000:-4000]) ** 2).mean())
    y = rp.apply(x, p["h"], rng.uniform(0, max(0.0, p["seconds"] - len(x) / 8000)), a.flat)
    for ant, off in ((0, 0.0), (1, a.ant2_snr_offset)):
        s = np.sqrt(8000 / 3000 * 10 ** (-(snr + off) / 10) / 2)
        y[:, ant] += s * (rng.standard_normal((len(x), 2)) @ [1, 1j])
    comb = rp.one_weight(y)
    y[:, 1] *= 10 ** (a.gain2 / 20)
    tag = d / f"{stem}_{snr:+g}dB_{seed}_path{k}{'f' if a.flat else ''}"
    y[:len(comb)].astype(np.complex64).tofile(f"{tag}.iq")
    comb.tofile(f"{tag}.comb")
    out = judge(a, h, tag, ref, decode(f"{tag}.iq", 8000, tag, a, runs, f"{tag}.comb"), d / stem)
    Path(f"{tag}.comb").unlink()
    return dict(wav=stem, snr=snr, seed=seed, path=k, echo=rp.echo_class(np.mean(p["spread"])), scores=out)


def sim(a, runs):
    import numpy as np
    (a.out / "sim").mkdir(parents=True, exist_ok=True)
    wavs = a.wavs or harness(a).DEFAULT_WAVS
    with ProcessPoolExecutor(a.jobs) as ex:
        refs = list(ex.map(sim_prepare, [(a, w) for w in wavs]))
        jobs = [(a, runs, st, ref, snr, seed) for snr in a.snrs for seed in a.seeds for st, ref in refs]
        if a.paths:
            import rade_paths
            npath = len(rade_paths.load(a.paths))
            rows = list(ex.map(path_trial, [(*j, k) for j in jobs for k in range(npath)]))
        else:
            rows = list(ex.map(sim_trial, jobs))
    names = list(rows[0]["scores"])
    if a.ref not in names:
        sys.exit(f"score_v2.py: --ref must be one of {' '.join(names)}")
    rng = np.random.default_rng(1)
    where = f"{a.paths.name}{' without echoes' if a.flat else ''}, {npath} paths" if a.paths else "2 MHz / 700 km"
    print(f"channel {where}, antenna 2 SNR {a.ant2_snr_offset:+g} dB, gain {a.gain2:+g} dB, level {a.level}; "
          f"{len(refs)} voices x {len(a.seeds)} channels per SNR; WER vs {a.ref}, 95 % interval")
    parts = [(f"SNR {s:+g} dB", [r for r in rows if r["snr"] == s]) for s in a.snrs]
    parts += [(e, [r for r in rows if r.get("echo") == e]) for e in ("one path", "echoes", "long echoes")] + [("all", rows)]
    for title, part in parts:
        sel = [r["scores"] for r in part]
        if not sel:
            continue
        print(f"\n{title}  ({len(sel)} trials)")
        print(f"  {'decoder':<16}{'WER':>7}{'ESTOI':>8}{'loss':>8}{'sync %':>8}   WER vs {a.ref}")
        for n in names:
            v = {k: np.array([s[n][k] for s in sel]) for k in ("wer", "estoi", "loss", "sync")}
            dw = v["wer"] - np.array([s[a.ref]["wer"] for s in sel])
            lo, hi = np.percentile(dw[rng.integers(0, len(dw), (4000, len(dw)))].mean(1), [2.5, 97.5])
            loss = np.nanmean(v["loss"]) if np.isfinite(v["loss"]).any() else float("nan")
            vs = "" if n == a.ref else f"{dw.mean():+.3f}  [{lo:+.3f}, {hi:+.3f}]"
            print(f"  {n:<16}{v['wer'].mean():7.3f}{v['estoi'].mean():8.3f}{loss:8.3f}{100 * v['sync'].mean():8.0f}   {vs}")
    return rows


# ------------------------------------------------------------------------------------------------------------------ on air

def wav_float(path):
    """The samples of a float32 WAV as written by the RADE window's Capture."""
    import numpy as np
    b = Path(path).read_bytes()
    ch, rate = int.from_bytes(b[22:24], "little"), int.from_bytes(b[24:28], "little")
    at = b.index(b"data", 12) + 8
    n = (len(b) - at) // (4 * ch)
    return np.frombuffer(b, "<f4", n * ch, at).reshape(n, ch), rate


def air_one(job):
    import numpy as np
    a, runs, path, stem = job
    path = Path(path)
    d = a.out / "air"
    comb, extra = None, []
    raw = d / f"{stem}.raw"
    if path.suffix == ".divc":
        sys.path.insert(0, str(ROOT / "test" / "diversity" / "devtools" / "py"))
        import cp_probe, divc
        f, _ = divc.open_divc(path)
        inv = divc.block_meta(f.read(208))["filter_high"] < 0
        f.close()
        x, y, rate, off = cp_probe.load(path)
        np.stack([x, y], 1).astype(np.complex64).tofile(raw)
        extra = ["--offset", str(off)] + ([] if inv else ["--conj"])
    else:
        s, rate = wav_float(path)
        if s.shape[1] != 4:
            sys.exit(f"score_v2.py: {path}: want the _ears48.wav (4 channels)")
        s.astype("<f4").tofile(raw)
        beside = path.name.removesuffix(".wav").removesuffix("_ears48")
        meta = path.with_name(beside + "_meta.txt")
        # what the engine did with Q: conjugated unless the effective invert was on
        if "rade_effective_invert: 1" not in (meta.read_text() if meta.exists() else ""):
            extra = ["--conj"]
        c = path.with_name(beside + "_comb8.wav")
        if c.exists():
            comb = d / f"{stem}.comb"
            wav_float(c)[0].astype("<f4").tofile(comb)
    res = decode(raw, rate, d / stem, a, runs, comb, extra)
    raw.unlink()
    if comb:
        comb.unlink()
    return dict(file=str(path), stem=stem, scores=res)


def air_listen(job):
    """How sure Whisper is of one decoder's speech, and how many words it makes of it."""
    a, stem, name, frames = job
    p = a.out / "air" / f"{stem}.{name}"
    logprob, words = float("nan"), 0
    if frames > 50:
        segs = list(whisper(a).transcribe(speech(f"{p}.s16"), beam_size=5, condition_on_previous_text=False)[0])
        words = sum(len(s.text.split()) for s in segs)
        t = sum(s.end - s.start for s in segs)
        if t > 0:
            logprob = sum(s.avg_logprob * (s.end - s.start) for s in segs) / t
        write_wav(f"{p}.wav", f"{p}.s16")
    for e in ("f32", "s16", "sym"):
        Path(f"{p}.{e}").unlink()
    return logprob, words


def air(a, runs):
    (a.out / "air").mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor(a.jobs) as ex:
        names = [Path(f).name.rsplit(".", 1)[0].removesuffix("_ears48") for f in a.files]
        names = [n if names.count(n) == 1 else f"{n}-{i + 1}" for i, n in enumerate(names)]      # the same name in two folders
        rows = list(ex.map(air_one, [(a, runs, f, n) for f, n in zip(a.files, names)]))
        heard = iter(ex.map(air_listen, [(a, r["stem"], n, s["frames"]) for r in rows for n, s in r["scores"].items()]))
        for r in rows:
            print(f"\n{r['stem']}   {r['file']}")
            print(f"  {'decoder':<16}{'sync s':>8}{'of s':>7}{'frames':>8}{'SNR dB':>8}{'log prob':>10}{'words':>7}  callsign")
            for n, s in r["scores"].items():
                s["logprob"], s["words"] = next(heard)
                print(f"  {n:<16}{s['sync']:8.1f}{s['total']:7.1f}{s['frames']:8d}{s['snr']:8.1f}{s['logprob']:10.2f}{s['words']:7d}  {s['call']}",
                      flush=True)
    print(f"\nlistening copies: {a.out / 'air'}")
    return rows


def main():
    a = parse_args()
    if a.what == "air" and not a.files:
        sys.exit("score_v2.py: air needs recordings")
    in_venv(a)
    a.out.mkdir(parents=True, exist_ok=True)
    subprocess.run(["make", "-s", "-C", str(T), "rade_v2_compare", f"RADE_SRC_DIR={SRC}", f"RADE_BLD_DIR={BLD}"], check=True)
    if a.what == "weights":
        for w in a.files:
            print(build_weights(a, w, True))
        return
    runs = []
    for flag, specs, dual in (("--single", a.single, False), ("--dual", a.dual, True)):
        for w in specs:
            runs += [flag, build_weights(a, w, dual)]
    rows = (sim if a.what == "sim" else air)(a, runs)
    out = a.out / f"results-{a.what}.json"
    lib = (BLD / "librade.rev").read_text().strip() if (BLD / "librade.rev").exists() else "?"
    out.write_text(json.dumps(dict(librade=lib, runs=runs, args={k: str(v) for k, v in vars(a).items()}, rows=rows), indent=1))
    print(f"results: {out}")


if __name__ == "__main__":
    main()

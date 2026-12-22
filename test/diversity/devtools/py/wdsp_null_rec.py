#!/usr/bin/env python3
"""DEVELOPMENT TOOL. Read a WDSP Null live record: captures/wdsp-null-<stamp>.csv.

The record is written beside a diversity capture by DIVCAP=1 builds of
devel/wdsp220 and devtest/everything (src/wdsp_null.c): one row per hand-over
of 1024 sample pairs to WDSP's estimator, plus event rows for what the
operator did. This prints

  - the events, with their times;
  - per --seg seconds: the estimator's state(s), coherence, the search
    figures (best bin, coherent bins against those needed), |W1/W0|, and the
    mix's output against arm 0 (out - p0, dB): what was heard, as a level;
  - the largest weight steps from one hand-over to the next (a step of the
    applied weight is the first suspect for a click or an echo-like sound);
  - with --capture: where the record sits in the capture, found by matching
    the record's arm-0 power per batch against the capture's, to the batch
    (1024 samples) and then to the sample.

Times are the record's own (seconds since it opened). Nothing here changes
either file.
"""
import argparse
import csv
import math
import struct
import sys

STATES = {0: 'Off', 1: 'Acquiring/Searching', 2: 'Nulling', 3: 'No local noise', 4: 'Held',
          5: 'Press Acquire', 6: 'Holding'}


def load(path):
    rows, events = [], []
    with open(path) as f:
        for r in csv.DictReader(f):
            if r['event']:
                events.append((float(r['t_s']), r['event']))
            else:
                rows.append({k: float(v) for k, v in r.items() if k != 'event' and v != ''})
    return rows, events


def ratio(r):
    """W1 / W0 as (magnitude, degrees)."""
    a, b, c, d = r['w0r'], r['w0i'], r['w1r'], r['w1i']
    den = a * a + b * b
    if den <= 0:
        return 0.0, 0.0
    wr, wi = (c * a + d * b) / den, (d * a - c * b) / den
    return math.hypot(wr, wi), math.degrees(math.atan2(wi, wr))


def align(rows, capture):
    import numpy as np
    sys.path.insert(0, __file__.rsplit('/', 1)[0])
    import divc
    f, h = divc.open_divc(capture)
    n = h['nfft']
    a0 = []
    while True:
        m = f.read(divc.BLK)
        if len(m) < divc.BLK or struct.unpack_from('<I', m, 0)[0] != divc.REC_MAGIC:
            break
        d = np.frombuffer(f.read(16 * n), dtype=np.complex64)
        a0.append(d[:n])
    x = np.concatenate(a0).astype(complex)
    B = 1024
    cap_db = 10 * np.log10(np.mean(np.abs(x[:len(x) // B * B].reshape(-1, B)) ** 2, axis=1) + 1e-30)
    rec_db = np.array([r['p0_db'] for r in rows])
    # coarse: the batch offset (in either direction) that best matches the two level series
    best, best_k = -2.0, 0
    for k in range(-len(rec_db) + 50, len(cap_db) - 50):
        lo, hi = max(0, k), min(len(cap_db), k + len(rec_db))
        if hi - lo < 50:
            continue
        a, b = cap_db[lo:hi], rec_db[lo - k:hi - k]
        c = np.corrcoef(a, b)[0, 1]
        if c > best:
            best, best_k = c, k
    # fine: the sample offset within +-1 batch, on the powers of 1024-sample windows
    lo = max(0, best_k)
    hi = min(len(cap_db), best_k + len(rec_db))
    want = rec_db[lo - best_k:hi - best_k]
    p = np.abs(x) ** 2
    cs = np.concatenate([[0], np.cumsum(p)])
    fine_best, fine_s = -2.0, 0
    for s in range(-B, B + 1, 8):
        st = lo * B + s
        if st < 0 or st + len(want) * B > len(x):
            continue
        idx = st + np.arange(len(want)) * B
        lv = 10 * np.log10((cs[idx + B] - cs[idx]) / B + 1e-30)
        c = np.corrcoef(lv, want)[0, 1]
        if c > fine_best:
            fine_best, fine_s = c, s
    return best_k, best, fine_s, fine_best, h['rate']


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('record')
    ap.add_argument('--seg', type=float, default=1.0)
    ap.add_argument('--steps', type=int, default=8, help='how many of the largest weight steps to list')
    ap.add_argument('--capture', help='the capture with the same stamp, to align the two')
    a = ap.parse_args()

    rows, events = load(a.record)
    if not rows:
        print('no data rows')
        return
    print(f"{a.record}: {len(rows)} hand-overs, {rows[0]['rate']:.0f} Hz, "
          f"{rows[-1]['t_s'] - rows[0]['t_s']:.1f} s, {rows[-1]['lost']:.0f} rows lost")
    print('events:')
    for t, e in events:
        print(f'  {t:7.2f} s  {e}')

    print(f"\n{'t (s)':>7} {'state':24} {'coh':>6} {'best':>5} {'coh/need':>8} {'|W1/W0|':>8} {'deg':>7} {'out-p0':>7}")
    t0, i = rows[0]['t_s'], 0
    while i < len(rows):
        seg = [r for r in rows[i:] if r['t_s'] < rows[i]['t_s'] + a.seg]
        i += len(seg)
        st = sorted({int(r['state']) for r in seg})
        last = seg[-1]
        mag, deg = ratio(last)
        d = sorted(r['out_db'] - r['p0_db'] for r in seg)[len(seg) // 2]
        print(f"{seg[0]['t_s'] - t0:7.2f} {'/'.join(STATES.get(s, str(s)) for s in st)[:24]:24} "
              f"{last['coherence']:6.3f} {last['s_best_bin']:5.2f} {last['s_coherent']:4.0f}/{last['s_needed']:<3.0f} "
              f"{mag:8.3f} {deg:7.1f} {d:+7.1f}")

    steps = []
    for p, r in zip(rows, rows[1:]):
        d = math.sqrt(sum((r[k] - p[k]) ** 2 for k in ('w0r', 'w0i', 'w1r', 'w1i')))
        steps.append((d, r['t_s'] - t0, int(p['state']), int(r['state'])))
    print(f'\nlargest weight steps between hand-overs (|dW|, time, state before -> after):')
    for d, t, s0, s1 in sorted(steps, reverse=True)[:a.steps]:
        print(f'  {d:8.3f} at {t:7.2f} s  {STATES.get(s0, s0)} -> {STATES.get(s1, s1)}')

    if a.capture:
        k, c, s, cf, rate = align(rows, a.capture)
        print(f'\nalignment: record batch 0 = capture sample {k * 1024 + s} '
              f'({(k * 1024 + s) / rate:.3f} s into the capture); coarse r = {c:.3f}, fine r = {cf:.3f}')


if __name__ == '__main__':
    main()

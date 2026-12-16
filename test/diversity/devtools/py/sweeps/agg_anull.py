# Aggregate bench_anull_wide.py and bench_anull_rade_cw.py: WDSP 2.20's
# Adaptive Null Estimator (anull_ref, floor mode, with and without Combine)
# against our engine (run_ref / score_rade's correlator) and the arms alone.
#
# usage: python3 agg_anull.py SCRATCH
#
# "Acted" is read from each floor run's ok column (a weight applied on any
# block), not from score_wideband's act percentages, which print nan for a
# capture with no signal blocks (or no noise blocks).
import csv, json, re, statistics as st, sys

SP = sys.argv[1]


def acted(name):
    return any(r['ok'] == '1' for r in csv.DictReader(open(f'{SP}/runs/{name}.floor.csv')))


def row(label, xs, unit='dB'):
    if not xs:
        print(f'  {label:50s} n=  0')
        return
    print(f'  {label:50s} n={len(xs):3d} mean {st.mean(xs):+6.2f} median {st.median(xs):+6.2f} '
          f'better>0.5 {sum(x > 0.5 for x in xs):3d} worse<-0.5 {sum(x < -0.5 for x in xs):3d}')


def wide():
    d = json.load(open(f'{SP}/wide.json'))
    print(f'WIDEBAND (score_wideband.py, passband SNR against a guard band): {len(d)} captures')
    for grp in ('all', 'band', 'carrier', 'digital'):
        G = {n: v for n, v in d.items() if grp == 'all' or v['ref'] == grp}
        A = [n for n in G if acted(n)]
        N = [n for n in G if n not in A]
        best = lambda v: max(v['arm0'], v['arm1'])
        print(f'\n== {grp}: {len(G)} captures; floor applied a weight on {len(A)}, never on {len(N)}')
        print(' from our engine\'s first action (its cold start taken out), dB:')
        for k in ('sum', 'null', 'floor', 'floorcmb'):
            row(f'{k} - better arm', [v[k]['from'] - best(v) for v in G.values()])
        for k in ('floor', 'floorcmb'):
            row(f'{k} - our Sum', [v[k]['from'] - v['sum']['from'] for v in G.values()])
        row('floor never acted: our Sum - floor (= arm0)', [G[n]['sum']['from'] - G[n]['floor']['from'] for n in N])
        row('floor acted: floor - arm0 (whole capture)', [G[n]['floor']['snr'] - G[n]['arm0'] for n in A])
        row('floor acted: floor - our Sum', [G[n]['floor']['from'] - G[n]['sum']['from'] for n in A])


def rade_cw():
    R = json.load(open(f'{SP}/rade_cw.json'))
    rade = {n: v for n, v in R.items() if v['ref'] == 'rade'}
    K = ('arm0', 'arm1', 'correlator', 'floor', 'floorcmb')
    ok = {n: v for n, v in rade.items() if all(k in v for k in K)}
    print(f'\nRADE V1 (score_rade, synced frames): {len(rade)} captures, {len(ok)} scored')
    print('  totals:', {k: sum(v[k]['sync'] for v in ok.values()) for k in K},
          'better arm per capture:', sum(max(v['arm0']['sync'], v['arm1']['sync']) for v in ok.values()))
    best = lambda v: max(v['arm0']['sync'], v['arm1']['sync'])
    for k in ('correlator', 'floor', 'floorcmb'):
        d = [v[k]['sync'] - best(v) for v in ok.values()]
        print(f'  {k:10s} - better arm: total {sum(d):+5d}, captures better {sum(x > 0 for x in d):2d}, worse {sum(x < 0 for x in d):2d}')
    for k in ('floor', 'floorcmb'):
        d = [v[k]['sync'] - v['correlator']['sync'] for v in ok.values()]
        print(f'  {k:10s} - correlator: total {sum(d):+5d}, captures better {sum(x > 0 for x in d):2d}, worse {sum(x < 0 for x in d):2d}')
    A = [n for n in ok if acted(n)]
    print(f'  floor applied a weight on {len(A)} RADE captures; synced frames there:')
    for n in sorted(A):
        print(f'    {n}', ' '.join(f'{k} {ok[n][k]["sync"]}' for k in K))

    segs = []
    for n, v in R.items():
        if v['ref'] != 'cw':
            continue
        cur = None
        for line in v['raw'].splitlines():
            m = re.match(r'# .*arm0 ([-+\d.]+) dB, arm1 ([-+\d.]+) dB', line)
            if m:
                cur = {'cap': n, 'arm0': float(m.group(1)), 'arm1': float(m.group(2))}
                segs.append(cur)
                continue
            m = re.match(r'\S+\.(cw|floor|floorcmb)\.csv\s+([-+\d.]+)', line)
            if m and cur is not None:
                cur[m.group(1)] = float(m.group(2))
    S = [s for s in segs if all(k in s for k in ('cw', 'floor', 'floorcmb'))]
    ncw = sum(1 for v in R.values() if v['ref'] == 'cw')
    print(f'\nCW (score_cw.py, key-down tone to noise): {ncw} captures, {len(S)} segments scored, '
          f'{len({s["cap"] for s in S})} captures with a segment')
    for k in ('cw', 'floor', 'floorcmb'):
        row(f'{k} - better arm', [s[k] - max(s['arm0'], s['arm1']) for s in S])
    for k in ('floor', 'floorcmb'):
        row(f'{k} - our CW', [s[k] - s['cw'] for s in S])


wide()
rade_cw()

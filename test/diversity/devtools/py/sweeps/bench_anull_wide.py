# WDSP 2.20 anull vs our engine on the wideband captures (Window, Carrier, FSK/Digital).
# usage (from the repo root): python3 test/diversity/devtools/py/sweeps/bench_anull_wide.py SCRATCH [JOBS]
# SCRATCH holds catalogue.tsv (catalogue.py > SCRATCH/catalogue.tsv); writes SCRATCH/runs/*.csv and SCRATCH/wide.json
import subprocess, sys, os, json, re, concurrent.futures as cf
ROOT=os.getcwd(); SP=sys.argv[1]; T=f'{ROOT}/test/diversity/devtools'
COH={'band':0.20,'carrier':0.30,'digital':0.30}
rows=[l.rstrip('\n').split('\t') for l in open(f'{SP}/catalogue.tsv')]
caps=[(r[0],r[5],float(r[4])) for r in rows if r[5] in COH]
os.makedirs(f'{SP}/runs',exist_ok=True)
RUNS=['sum','null','floor','floorcmb']
def runs_for(name,ref):
    c=f'{ROOT}/captures/{name}'; o=lambda k:f'{SP}/runs/{name}.{k}.csv'
    base=[f'{T}/run_ref',c,'--ref',ref,'--weighting','flat','--cohmin',str(COH[ref]),'--follow','1']
    return {'sum':base+['--mode','sum','--out',o('sum')],
            'null':base+['--mode','null','--out',o('null')],
            'floor':[f'{T}/anull_ref',c,'--out',o('floor')],
            'floorcmb':[f'{T}/anull_ref',c,'--combine','--out',o('floorcmb')]}, o
def job(cap):
    name,ref,dur=cap; cmds,o=runs_for(name,ref)
    for k in RUNS:
        if not os.path.exists(o(k)):
            subprocess.run(cmds[k],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=1800,cwd=ROOT)
    out=subprocess.run(['python3',f'{T}/py/score_wideband.py',f'{ROOT}/captures/{name}']+[o(k) for k in RUNS],capture_output=True,text=True,cwd=f'{T}/py')
    res={'ref':ref,'dur':dur,'raw':out.stdout,'err':out.stderr[-500:]}
    m=re.search(r'(\d+) % signal; arm0 ([-+\d.]+) dB, arm1 ([-+\d.]+) dB',out.stdout)
    if m: res.update(sig=int(m.group(1)),arm0=float(m.group(2)),arm1=float(m.group(3)))
    L=out.stdout.splitlines(); hdr=[i for i,l in enumerate(L) if l.startswith('run ')]
    rowsk=L[hdr[0]+1:hdr[0]+1+len(RUNS)] if hdr else []
    for k,line in zip(RUNS,rowsk):
                f=line.split(); res[k]={'snr':float(f[1]),'from':None if f[3]=='n/a' else float(f[3]),'act_sig':float(f[4].rstrip('%')),'act_noise':float(f[5].rstrip('%')),'w_sig':float(f[7]),'w_noise':float(f[8])}
    return name,res
results={}
with cf.ThreadPoolExecutor(int(sys.argv[2]) if len(sys.argv)>2 else 12) as ex:
    for i,(n,r) in enumerate(ex.map(job,caps)):
        results[n]=r
        if i%10==0: print(i,len(caps),flush=True)
json.dump(results,open(f'{SP}/wide.json','w'),indent=1)
print('done',len(results))

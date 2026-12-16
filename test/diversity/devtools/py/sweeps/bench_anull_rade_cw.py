# WDSP 2.20 anull vs our engine: RADE V1 captures (score_rade, decode) and CW captures (score_cw.py).
# usage (from the repo root, score_rade built per README): python3 test/diversity/devtools/py/sweeps/bench_anull_rade_cw.py SCRATCH JOBS
import subprocess, sys, os, json, re, concurrent.futures as cf
ROOT=os.getcwd(); SP=sys.argv[1]; T=f'{ROOT}/test/diversity/devtools'
D=os.path.expanduser('~/sdr/freedv-gui/build_linux/_deps/freedv_backend-build')
ENV=dict(os.environ, LD_LIBRARY_PATH=f'{D}/rade_build/src')
rows=[l.rstrip('\n').split('\t') for l in open(f'{SP}/catalogue.tsv')]
caps=[(r[0],r[5]) for r in rows if r[5] in ('rade','cw')]
o=lambda n,k:f'{SP}/runs/{n}.{k}.csv'
def job(c):
    name,ref=c; cap=f'{ROOT}/captures/{name}'
    for k,extra in (('floor',[]),('floorcmb',['--combine'])):
        if not os.path.exists(o(name,k)):
            subprocess.run([f'{T}/anull_ref',cap,'--out',o(name,k)]+extra,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,cwd=ROOT)
    res={'ref':ref}
    if ref=='rade':
        out=subprocess.run([f'{T}/score_rade',cap,'--weights',f'floor={o(name,"floor")}','--weights',f'floorcmb={o(name,"floorcmb")}'],capture_output=True,text=True,env=ENV,cwd=ROOT)
        res['raw']=out.stdout; res['err']=out.stderr[-300:]
        for m in re.finditer(r'^(arm0|arm1|correlator|floor|floorcmb)\s+(\d+)\s+(\d+)\s+([\d.]+)%\s+([-\d.]+)',out.stdout,re.M):
            res[m.group(1)]={'rx':int(m.group(2)),'sync':int(m.group(3)),'snr':float(m.group(5))}
    else:
        if not os.path.exists(o(name,'cw')):
            subprocess.run([f'{T}/run_ref',cap,'--ref','cw','--mode','sum','--weighting','flat','--cohmin','0.10','--follow','1','--out',o(name,'cw')],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,cwd=ROOT)
        out=subprocess.run(['python3',f'{T}/py/score_cw.py',cap,o(name,'cw'),o(name,'floor'),o(name,'floorcmb')],capture_output=True,text=True,cwd=f'{T}/py')
        res['raw']=out.stdout; res['err']=out.stderr[-300:]
    return name,res
R={}
with cf.ThreadPoolExecutor(int(sys.argv[2])) as ex:
    for i,(n,r) in enumerate(ex.map(job,caps)):
        R[n]=r
        if i%10==0: print(i,len(caps),flush=True)
json.dump(R,open(f'{SP}/rade_cw.json','w'),indent=1); print('done',len(R))

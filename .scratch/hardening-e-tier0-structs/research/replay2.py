import subprocess, sys, glob, os
def syms(path, defined):
    out = subprocess.run(['nm','-D','--defined-only' if defined else '--undefined-only',path],capture_output=True,text=True).stdout.split('\n')
    s=set()
    for l in out:
        p=l.split()
        if not p: continue
        n=p[-1]
        if not defined and '@' in n: continue
        s.add(n.split('@')[0])
    return s
dm=lambda xs: subprocess.run(['c++filt'],input='\n'.join(xs),capture_output=True,text=True).stdout.strip().split('\n') if xs else []
SYS=set(open('/tmp/e01_sys.txt').read().split())
T=os.path.expanduser('~/dev/cs2-0downtime-mod-stack-poc/research-archive/B/tier0')
snaps=[(os.path.basename(f)[9:19],syms(f,True)) for f in sorted(glob.glob(T+'/*.so'))]
for b,d in (('1.41.9.7','2026-11-12'),('1.42.0.1','2026-11-23')):
    snaps.append((d+'g',syms(os.path.expanduser(f'~/dev/cs2-builds/{b}/linux/libtier0.so'),True)))
allt0=set().union(*[s for _,s in snaps])
for r in sys.argv[1:]:
    name,date,path=r.split('=')
    u=syms(path,False); t0=sorted((u & allt0) - SYS)
    open(f'/tmp/e01_t0_{name}.txt','w').write('\n'.join(t0)+'\n')
    row=[]; first=None
    for d,s in snaps:
        miss=[x for x in t0 if x not in s]; row.append(f'{d[2:]}:{len(miss)}')
        if d>date and first is None: first=(d,miss)
    print(f'== {name} ({date}) tier0-only imports={len(t0)} | '+' '.join(row))
    if first and first[1]: print(f'   next snapshot {first[0]} missing: '+' | '.join(dm(first[1])))

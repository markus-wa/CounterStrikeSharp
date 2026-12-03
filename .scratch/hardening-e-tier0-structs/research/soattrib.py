import subprocess,re,sys,collections
so,listf=sys.argv[1],sys.argv[2]; want=set(open(listf).read().split())
# GOT addresses for GLOB_DAT / JUMP_SLOT relocs
got={}
for l in subprocess.run(['readelf','-rW',so],capture_output=True,text=True).stdout.split('\n'):
    p=l.split()
    if len(p)>=5 and re.match(r'^[0-9a-f]{8,}$',p[0]):
        s=p[4].split('@')[0]
        if s in want: got[int(p[0],16)]=s
out=subprocess.run(['objdump','-d','--no-show-raw-insn','-w',so],capture_output=True,text=True).stdout
res=collections.defaultdict(set); func=None; plt={}
for l in out.split('\n'):
    m=re.match(r'^([0-9a-f]+) <(.+)>:$',l)
    if m: func=m.group(2); continue
    m=re.search(r'<(\S+?)@plt>',l)
    if m and m.group(1) in want and not func.endswith('@plt'): res[m.group(1)].add(func); continue
    m=re.search(r'#\s*([0-9a-f]+)\s*<',l) or re.search(r'#\s*0x([0-9a-f]+)',l)
    if m and int(m.group(1),16) in got and func and not func.endswith('@plt') and not func.startswith('.plt'): res[got[int(m.group(1),16)]].add(func)
dm=lambda x: subprocess.run(['c++filt'],input=x,capture_output=True,text=True).stdout.strip()
for s in sorted(want):
    fs=sorted(dm(f) for f in res.get(s,[]))
    print(dm(s),'<=', ' ;; '.join(f[:90] for f in fs[:5]), f'(+{len(fs)-5})' if len(fs)>5 else '' if fs else '(no code ref found)')

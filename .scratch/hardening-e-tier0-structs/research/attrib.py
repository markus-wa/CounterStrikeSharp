import subprocess, re, collections, sys
B='/tmp/e01-build/CMakeFiles/counterstrikesharp.dir/'
imps=set(open('/tmp/e01_t0_specc.txt').read().split())
trace=[l.replace('/usr/bin/ld: ','').split(': reference to ') for l in open('/tmp/e01_trace.txt') if 'reference to' in l]
res=collections.defaultdict(lambda: collections.defaultdict(set))  # sym -> obj -> funcs
for obj,sym in trace:
    sym=sym.strip()
    if obj.endswith('.a)') or '.a(' in obj: res[sym][obj].add('(archive member)'); continue
    if obj.endswith('.so'): continue
    res[sym][obj]
objs=sorted(set(o for o,_ in trace if o.endswith('.o')))
for obj in objs:
    out=subprocess.run(['objdump','-dr','--no-show-raw-insn',B+obj],capture_output=True,text=True).stdout
    func=None
    for l in out.split('\n'):
        m=re.match(r'^[0-9a-f]+ <(.+)>:$',l)
        if m: func=m.group(1); continue
        m=re.search(r'R_X86_64_\w+\s+(\S+?)(?:[-+]0x[0-9a-f]+)?$',l.strip())
        if m and m.group(1) in imps: res[m.group(1)][obj].add(func)
    # data relocs (vtables etc.)
    out=subprocess.run(['objdump','-r',B+obj],capture_output=True,text=True).stdout
    sec=None
    for l in out.split('\n'):
        m=re.match(r'RELOCATION RECORDS FOR \[(.+)\]:',l)
        if m: sec=m.group(1); continue
        p=l.split()
        if len(p)==3 and not sec.startswith('.text'):
            s=re.sub(r'[-+]0x[0-9a-f]+$','',p[2])
            if s in imps: res[s][obj].add('[data '+sec+']')
dm=lambda x: subprocess.run(['c++filt'],input=x,capture_output=True,text=True).stdout.strip()
for sym in sorted(res, key=lambda s: dm(s)):
    print('##',dm(sym))
    for obj,fs in sorted(res[sym].items()):
        fl=sorted(set(dm(f) if f else '?' for f in fs))
        print('   ',obj.replace('libraries/hl2sdk-cs2/','SDK:'),'|', ' ;; '.join(f[:110] for f in fl[:6]), '(+%d)'%(len(fl)-6) if len(fl)>6 else '')

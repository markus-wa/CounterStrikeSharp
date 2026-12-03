import re,collections
cur=None; d=collections.OrderedDict()
for l in open('/tmp/e01_attrib.txt'):
    if l.startswith('## '): cur=l[3:].strip(); d[cur]=[]; continue
    obj,funcs=l.strip().split(' | ',1)
    funcs=re.sub(r'\(\+\d+\)\s*$','',funcs)
    d[cur].append((obj,[f.strip() for f in funcs.split(' ;; ')]))
for sym,refs in d.items():
    cats=collections.defaultdict(set)
    for obj,fs in refs:
        if '.a(' in obj: cats['lib'].add(obj.split('/')[-1]); continue
        if obj.startswith('SDK:'): cats['sdksrc'].add(obj[4:].replace('.cpp.o','')); continue
        for f in fs:
            own = f.startswith('counterstrikesharp::') or re.match(r'^(\(anonymous namespace\)|[a-z_]\w*\(|Detour|Hook_|Native|.*::On[A-Z])',f) is not None
            cats['own' if own else 'inl'].add(f.split('(')[0][:60]+'@'+obj.split('/')[-1].replace('.cpp.o',''))
    print(sym[:70].ljust(70), ' | '.join(f"{k}:{','.join(sorted(v)[:3])}{'…' if len(v)>3 else ''}" for k,v in cats.items())[:400])

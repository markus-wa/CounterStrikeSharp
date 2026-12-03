# Spec E backtest on top of A+B+C (specsplit/split.py) -- run: python3 -P e_split.py <research dir>
# Only the 7 incidents still hard outages after ABC change. Per incident, measured in E/01:
#   link = CounterStrikeSharp itself failed to link against the new tier0 (nm -D replay, E/01 Q1/Q3)
#   struct = a hard-coded struct layout changed (report table "Hard-coded struct layouts")
#   mm = Metamod's own outage in hours (own-loader/findings.md S1); the floor while loaded through Metamod
# Assumption kept from G1/split.py: with spec C's kill switch, G (IGameSystem) and M (semantic) items leave the
# server up with the feature off ("softer"); only link and struct items keep the server down after ABC.
import sys
exec(open(sys.argv[1]+'/specsplit/split.py').read().split("print('id  items")[0])
E={ # id: (link, struct, mm_hours)
 6:(False,True,12.5),   # Feb 2024 CtA: Metamod-only link break (KeyValues::GetString); SubclassID +8->+4
 14:(True,False,22.0),  # Armory: _AssertValid* (static tier1.a) + CSplitString::Construct (keyvalues3.cpp)
 16:(False,True,0.0),   # Dec 2024: CEntitySystem listener vector (SDK header)
 20:(True,True,68.2),   # Jul 2025: 14 tier0 symbols; CheckTransmit/NetworkStateChanged/ConVar/KV3/UtlMemory
 25:(False,True,14.4),  # Oct 2025: CEntityIdentity 0x78->0x70, EmitSound_t
 29:(False,True,18.6),  # Jan 2026: CPlayerPawnComponent +0x30->+0x38, listener hack, CSchemaSystem headers
 33:(True,False,11.0),  # Jul 2026: g_bUpdateStringTokenDatabase (inline CUtlStringToken)
 32:(True,False,10.0),  # Apr 2026 AG2: ThreadAtomicNotifyOne(Pj)->(PKj); G1 has no L item here, so ABC says 'S'
}
FIX32='--fix32' in sys.argv
def out_h(i,t0,st,d):
    first=i[5]
    u = outcome(i,'ABC')=='U' or (FIX32 and i[0]==32)
    if not u or i[4] not in OUT or first is None: return 0.0
    link,struct,mm=E[i[0]]
    if (link and not t0) or (struct and not st): return first
    return 0.0 if d else min(first,mm)
print(('corrected: #32 AG2 is a link break' if FIX32 else 'as modelled in G1/split.py')+f"\n{'scenario':22s} {'outage h':>8s}  per incident (6,14,16,20,25,29,32,33)")
for name,t0,st in (('ABC',0,0),('ABC+tier0',1,0),('ABC+structs',0,1),('ABC+tier0+structs',1,1)):
    for d in (False,True):
        hs=[out_h(i,t0,st,d) for i in I if i[0] in E]
        print(f"{name+(' +D' if d else ''):22s} {sum(hs):8.1f}  {' '.join(f'{h:g}' for h in hs)}")

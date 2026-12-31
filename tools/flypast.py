#!/usr/bin/env python3
"""Fly low past an opened prison at full speed, toward home, without dodging,
and count how often its tanks (level 1), jeeps (level 2) or hovercraft (level 3) fire and hit.

  tools/flypast.py [PASSES] [ROM_DIR]     # 12 passes at each height; the built ROM
"""
import sys,subprocess,statistics as st,re,tempfile
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import playtest as p
B=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else p.BUILD
p.ROM=B/"RPMegaChopperII.rp6502"; p.ELF=B/"RPMegaChopperII.elf"; p.EMU=B/"rp6502-emu"
SY=p.symbols(); N=int(re.search(r"SPR_EBULLET_COUNT (\d+)",(p.ROOT/"src/xram.h").read_text()).group(1))
def hover(frames):   # level flight: 3 frames up in every 13
    return "press w\nrun 3\nrelease w\nrun 10\n"*(frames//13)
def run(a):
    stage,y,seed=a; D=p.LEVEL_DOORS[stage-1][-1]
    t=f"run {30+seed*7}\npoke {{first_level}} {stage-1}\npoke {{lfsr_state}} {p.le(seed*7919+4321&65535|1,2)}\n"+p.tap("z")+f"run {30+seed*3}\npoke {{chopper_invulnerable}} 1\n"
    t+=p.place(D+84,172)+"press a\nrun 2\nrelease a\nrun 4\npress z\nrun 30\nrelease z\n"+p.place(D+84,60)+hover(700+seed*17)
    t+="press x\nrun 2\nrelease x\nrun 24\npress x\nrun 2\nrelease x\nrun 24\n"+p.place(D-560,y)+hover(130)
    t+=p.place(D-560,y)+"poke {chopper_invulnerable} 0\npress d\n"
    dump=f"dump {{ebullets}} {N*15}\ndump {{test_stats}} 10\n"
    for i in range(36): t+="press w\nrun 3\nrelease w\n"+dump+"run 5\n"+dump+"run 5\n"+dump
    t=re.sub(r"\{(\w+)\}",lambda m:hex(SY[m.group(1)]),t)
    d=tempfile.mkdtemp(prefix='flypast'); f=Path(d)/"s.txt"; f.write_text(t)
    o=subprocess.run([str(p.EMU),str(p.ROM),"--memseed",str(seed+1),"--mute","--script",str(f),"--save-file",d+"/v"],cwd=d,capture_output=True,text=True).stdout
    b=[int(x,16) for l in o.splitlines() if re.fullmatch(r"([0-9A-Fa-f]{2} ?)+",l.strip()) for x in l.split()]
    rec=N*15+10; shots=0; prev=[None]*N; lives0=None
    for k in range(0,len(b)-rec+1,rec):
        r=b[k:k+rec]; lv=r[N*15+4]; lives0=lives0 or lv
        for i in range(N):
            q=r[i*15:i*15+15]; age=q[13] if q[0] else None
            if age is not None and (prev[i] is None or age<prev[i]): shots+=1
            prev[i]=age
        if lv<lives0: return a,shots,True
    return a,shots,False
LEVELS=(1,2,3)
K=int(sys.argv[1]) if len(sys.argv)>1 else 12
J=[(g,y,s) for g in LEVELS for y in (165,125) for s in range(K)]
with ThreadPoolExecutor(8) as ex: R=list(ex.map(run,J))
for g in LEVELS:
    for y in (165,125):
        q=[r for r in R if r[0][:2]==(g,y)]
        print(f"level {g} height {189-y:3}: passes with a shot {sum(r[1]>0 for r in q)}/{K}, shots a pass {st.mean(r[1] for r in q):.1f}, shot down {sum(r[2] for r in q)}/{K}")

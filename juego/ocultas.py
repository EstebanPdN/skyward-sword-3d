#!/usr/bin/env python3
"""ocultas.py [-jN]: virtuales que tapan otra virtual con distinta firma en vez de sustituirla. Suele ser un error de la decompilación."""
import pathlib,re,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
P=pathlib.Path(__file__).resolve().parent; S=P.parent.parent/'ss'; GEN=P.parent/'build/juego/gen'
G=pathlib.Path.home()/'devkitpro/devkitARM/bin/arm-none-eabi-g++'
F=[x for x in re.search(r"^F='(.*)'\.split",(P/'sondeo.py').read_text(),re.M)[1].split() if x!='-w']+['-Woverloaded-virtual=1','-fdiagnostics-plain-output']
A=re.compile(r"^(.*?):(\d+):\d+: warning: '(.*)' was hidden"); N=re.compile(r"^(.*?):(\d+):\d+: note:\s+by '(.*)'")
def uno(f):
    e=subprocess.run([str(G),*F,'-include',str(P/'compat.h'),*sum((['-I',str(x)] for x in(P/'include',GEN/'include',S/'include',S/'src',S/'build/SOUE01/include')),[]),str(f)],cwd=S,capture_output=True,text=True,errors='replace').stderr
    r=set(); ultimo=None
    for l in e.split('\n'):
        if m:=A.match(l): ultimo=m
        elif (m:=N.match(l)) and ultimo:
            if m[3].startswith('virtual'): r.add((m[1].split('/ss/')[-1]+':'+m[2],m[3],ultimo[3],ultimo[1].split('/ss/')[-1]+':'+ultimo[2]))
            ultimo=None
    return len(re.findall('was hidden',e)),r
if __name__=='__main__':
    L=[f for d in 'd toBeSorted REL'.split() for f in sorted((S/'src'/d).rglob('*.cpp'))]; V=set(); avisos=0
    with ThreadPoolExecutor(next((int(a[2:]) for a in sys.argv[1:] if a.startswith('-j')),4)) as x:
        for n,r in x.map(uno,L): avisos+=n; V|=r
    for v in sorted(V): print(' | '.join(v))
    print(len(V),'ocultas,',avisos,'avisos en',len(L),'archivos')

#!/usr/bin/env python3
"""avisos.py [-W...]: pasa el compilador de la 3DS por todo el juego solo para avisos (por defecto, funciones que no devuelven lo que prometen)."""
import re,subprocess,sys,collections; from concurrent.futures import ThreadPoolExecutor
a=open('objetos.py').read(); a=a[:a.index("subprocess.run([sys.executable")]; sys.argv,av=[sys.argv[0]],sys.argv[1:] or ['-Wreturn-type']; exec(a)
F=[x for x in F if x not in('-w','-c','-O2')]+['-fsyntax-only','-Wno-all',*av]
SUST={'src/d/d_dylink.cpp','src/nw4r/g3d/g3d_scnrfl.cpp'}; L=[f for d in 'c d egg f m nw4r s toBeSorted REL JSystem'.split() for f in sorted((S/'src'/d).rglob('*.cpp')) if str(f.relative_to(S)) not in SUST]
def uno(f):
    g=GEN/f.relative_to(S); c=subprocess.run([str(K/'arm-none-eabi-g++'),*F,'-x','c++','-include',str(P/'compat.h'),*sum((['-I',str(x)] for x in(P/'include',GEN/'include',S/'include',S/'src',S/'build/SOUE01/include',f.parent)),[]),str(g if g.exists() else f)],cwd=S,capture_output=True)
    return [l for l in c.stderr.decode(errors='replace').splitlines() if 'warning:' in l]
R=collections.Counter()
with ThreadPoolExecutor(8) as x:
    for l in x.map(uno,L): R.update({re.sub(r'^.*?/(?=(src|include)/)','',q) for q in l if '[-W' in q and any(w.lstrip('-W') in q for w in av)})
for k,n in sorted(R.items()): print(n,k)

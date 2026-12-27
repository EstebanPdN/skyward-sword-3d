#!/usr/bin/env python3
"""sondeo.py [filtro] [-j N]: pasa el código decompilado por el compilador de la 3DS (solo sintaxis) y agrupa los errores por causa."""
import collections,os,pathlib,re,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
P=pathlib.Path(__file__).resolve().parent; S=P.parent.parent/'ss'; K=pathlib.Path(os.environ.get('DEVKITPRO') or pathlib.Path.home()/'devkitpro')
G=K/'devkitARM/bin/arm-none-eabi-g++'
F='-std=gnu++20 -fsyntax-only -w -fpermissive -fno-exceptions -fno-rtti -fno-strict-aliasing -fshort-wchar -funsigned-char -fno-short-enums -fno-allocation-dce -fno-aggressive-loop-optimizations -ftrivial-auto-var-init=zero -fno-math-errno -fcheck-new -flifetime-dse=1 -fno-threadsafe-statics -fmax-errors=60 -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -DPLATFORM_3DS -DNON_MATCHING -DVERSION_SOUE01 -DBUILD_VERSION=0'.split()
args=[a for a in sys.argv[1:] if not a.startswith('-j')]; j=next((int(a[2:]) for a in sys.argv[1:] if a.startswith('-j')),4); filtro=re.compile(args[0] if args else '.')
SUSTITUIDOS={'src/d/d_dylink.cpp','src/nw4r/g3d/g3d_scnrfl.cpp'} # los hace port/juego/sistema, o son de los Mii
N=P/'nativo'
L=[f for d in 'c d egg f m nw4r s toBeSorted REL JSystem'.split() for f in sorted((S/'src'/d).rglob('*.cpp')) if filtro.search(str(f.relative_to(S))) and str(f.relative_to(S)) not in SUSTITUIDOS]
GEN=P.parent/'build/juego/gen'
def uno(f):
    n=N/f.relative_to(S); g=n if n.exists() else GEN/f.relative_to(S)
    r=subprocess.run([str(G),*F,'-include',str(P/'compat.h'),'-I',str(N/'include'),'-I',str(P.parent/'render/include'),'-I',str(P/'include'),'-I',str(GEN/'include'),'-I',str(S/'include'),'-I',str(S/'src'),'-I',str(S/'build/SOUE01/include'),'-I',str(f.parent),str(g if g.exists() else f)],cwd=S,capture_output=True,text=True,errors='replace')
    return f,r.returncode,re.findall(r'^(\S[^:\n]*):(\d+):\d+: (?:fatal )?error: (.*)$',r.stderr,re.M)
subprocess.run([sys.executable,str(P/'gekko.py'),str(S),str(GEN)],stdout=subprocess.DEVNULL,check=True)
C=collections.Counter(); T=collections.defaultdict(set); ej={}; ok=0; malos=[]
with ThreadPoolExecutor(j) as x:
    for f,rc,e in x.map(uno,L):
        if rc==0: ok+=1; continue
        malos.append((len(e),str(f.relative_to(S))))
        for a,l,m in e:
            a=os.path.relpath(a,S) if os.path.isabs(a) else a
            cab=a.startswith('include') or a.startswith('../'); k=(a+':'+l+' '+m) if cab else re.sub(r"'[^']*'","'…'",m); k=k[:170]
            C[k]+=1; T[k].add(f); ej.setdefault(k,a+':'+l+' '+m[:120])
print(f'{ok} de {len(L)} archivos pasan'); 
for k,v in sorted(T.items(),key=lambda t:-len(t[1]))[:30]: print(len(v),'archivos',C[k],'veces |',ej[k])
(P/'malos.txt').write_text('\n'.join(f'{n} {f}' for n,f in sorted(malos)))

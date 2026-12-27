#!/usr/bin/env python3
"""objetos.py [-jN] [-t]: compila de verdad el código del juego para la 3DS (build/juego/obj) y cuenta qué falta por enlazar.
-t: con rastro de llamadas (build/juego/obj_t), para enlaza.py -t. -p: para medir cada función (obj_p), para enlaza.py -p.
-a: avisa de cada lectura de un sitio que no es múltiplo de su tamaño (obj_a), para enlaza.py -a: la consola falla en ellas y el emulador no.
    Solo en lo que lee datos del disco, que con todo el juego no cabe en la memoria."""
import collections,hashlib,os,pathlib,re,shutil,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
P=pathlib.Path(__file__).resolve().parent; S=(P.parent.parent/'ss').resolve(); B=P.parent/'build/juego'; GEN=B/'gen'; O=B/('obj_t' if '-t' in sys.argv else 'obj_p' if '-p' in sys.argv else 'obj_a' if '-a' in sys.argv else 'obj')
K=pathlib.Path(os.environ.get('DEVKITPRO') or pathlib.Path.home()/'devkitpro')/'devkitARM/bin'
src=(P/'sondeo.py').read_text(); F=[x for x in re.search(r"^F='(.*)'\.split",src,re.M)[1].split() if x not in('-fsyntax-only','-fmax-errors=60')]+['-O2','-ffunction-sections','-fdata-sections','-mword-relocations','-c']
if '-t' in sys.argv: F+=['-finstrument-functions','-finstrument-functions-exclude-file-list=include/,m_heap,eggAssert','-fno-optimize-sibling-calls']
if '-p' in sys.argv: F+=['-pg']
j=next((int(a[2:]) for a in sys.argv[1:] if a.startswith('-j')),4)
subprocess.run([sys.executable,str(P/'gekko.py'),str(S),str(GEN)],stdout=subprocess.DEVNULL,check=True)
SUSTITUIDOS={'src/d/d_dylink.cpp','src/nw4r/g3d/g3d_scnrfl.cpp'} # los hace port/juego/sistema, o son de los Mii
L=sorted((S/'src/libms').glob('*.c'))+[f for d in 'c d egg f m nw4r s toBeSorted REL JSystem'.split() for f in sorted((S/'src'/d).rglob('*.cpp')) if str(f.relative_to(S)) not in SUSTITUIDOS]
N=P/'nativo'  # sustitutos nativos: misma ruta que en ss/; los que no existen en ss/ se compilan también
L+=[f for f in sorted(N.rglob('*.cpp')) if not (S/f.relative_to(N)).exists()]
CACHE=S.parent/'.cache_obj'; CACHE.mkdir(exist_ok=True); # compartida por todas las ramas
def opciones(r): return [*F,'-fsanitize=alignment'] if '-a' in sys.argv and str(r).startswith(('src/nw4r','src/egg','src/m/','src/JSystem','src/port','src/toBeSorted','src/d/col','src/d/d_')) else F
_F={}
def fecha(x):
    if x not in _F:
        try: _F[x]=os.stat(x if x[0]=='/' else S/x).st_mtime
        except OSError: _F[x]=1e18
    return _F[x]
def uno(f):
    r=f.relative_to(S) if f.is_relative_to(S) else f.relative_to(N); g=N/r if (N/r).exists() else GEN/r; o=(O/r).with_suffix('.o'); o.parent.mkdir(parents=True,exist_ok=True)
    d=o.with_suffix('.d')
    if o.exists() and d.exists():
        m=o.stat().st_mtime; q=[f,P/'sondeo.py',P/'compat.h',*([g] if g.exists() else []),*re.findall(r'(?:\\ |[^\s\\])+',d.read_text().split(': ',1)[-1])]
        q=[str(x).replace('\\ ',' ') for x in q]; q+=[str(y/x[x.rindex('include/'):]) for x in q if 'include/' in x for y in(GEN,N) if (y/x[x.rindex('include/'):]).exists()] # una cabecera parcheada desde hace poco
        if all(fecha(x)<m for x in q): return o,True
    op=opciones(r); q=[str(K/'arm-none-eabi-g++'),*op,f'-fmacro-prefix-map={P.parent}=port','-x','c++','-include',str(P/'compat.h'),*sum((['-I',str(x)] for x in(N/'include',P.parent/'render/include',P/'include',GEN/'include',S/'include',S/'src',S/'build/SOUE01/include',f.parent)),[]),str(g if g.exists() else f)]
    e=subprocess.run([*[x for x in q if x!='-c'],'-E','-P','-MMD','-MF',str(d),'-MT',str(o)],cwd=S,capture_output=True); h=CACHE/(hashlib.sha256(' '.join(op).encode()+e.stdout).hexdigest()+'.o')
    if e.returncode==0 and h.exists(): shutil.copyfile(h,o); os.utime(h); return o,True # otra rama ya compiló este mismo texto
    c=subprocess.run([*q,'-o',str(o)],cwd=S,capture_output=True)
    if c.returncode==0 and e.returncode==0: v=h.with_suffix(f'.{os.getpid()}.{id(f)}'); shutil.copyfile(o,v); os.replace(v,h)
    if c.returncode: print(r,*[l.split(': ',1)[-1] for l in c.stderr.decode(errors='replace').splitlines() if 'error' in l][:3],sep='\n    ')
    return o,c.returncode==0
with ThreadPoolExecutor(j) as x: R=list(x.map(uno,L))
ok=[o for o,b in R if b]; print(len(ok),'de',len(L),'archivos compilados')
D=set(); U=collections.Counter()
for i in range(0,len(ok),200):
    for l in subprocess.run([str(K/'arm-none-eabi-nm'),'-A',*map(str,ok[i:i+200])],capture_output=True,text=True).stdout.splitlines():
        m=re.match(r'.*?\.o:\s*([0-9a-f]*)\s+(\w) (.*)$',l)
        if not m: continue
        if m[2]=='U': U[m[3]]+=1
        else: D.add(m[3])
F_=[(n,k) for k,n in U.items() if k not in D]; F_.sort(reverse=True)
(B/'faltan.txt').write_text('\n'.join(f'{n} {k}' for n,k in F_)); print(len(F_),'símbolos sin definir')
t=subprocess.run([str(K/'arm-none-eabi-size'),'-t',*map(str,ok)],capture_output=True,text=True).stdout.splitlines()[-1]; print('text data bss:',t)

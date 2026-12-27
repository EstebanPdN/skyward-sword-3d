#!/usr/bin/env python3
"""choques.py [-t]: nombres que dos archivos del juego ya compilado (objetos.py) definen de forma distinta.
En la Wii cada módulo tiene los suyos; aquí todo es un programa y el enlazador se queda con el primero sin decir nada:
un objeto acaba con las funciones de otro. Se arreglan con un parche en gekko.py que cambie el nombre en uno de los dos.
Los marcados con ? son funciones en línea que solo difieren en tamaño: casi siempre, la misma con más o menos cosas dentro."""
import collections,hashlib,pathlib,re,struct,sys
P=pathlib.Path(__file__).resolve().parent; S=(P.parent.parent/'ss').resolve(); O=P.parent/'build/juego'/('obj_t' if '-t' in sys.argv else 'obj')
def simbolos(p):
    d=p.read_bytes(); sh,=struct.unpack_from('<I',d,32); n,k=struct.unpack_from('<HH',d,48); S=[struct.unpack_from('<10I',d,sh+40*i) for i in range(n)]
    cad=lambda o:d[o:d.index(b'\0',o)].decode(); y=next((s for s in S if s[1]==2),None)
    if not y: return
    N=[(cad(S[y[6]][4]+a),v,z,i,x) for a,v,z,i,_,x in struct.iter_unpack('<IIIBBH',d[y[4]:y[4]+y[5]])]; R=collections.defaultdict(list)
    for s in S:
        if s[1]==9: R[s[7]]+=[(o,i&255,N[i>>8][0] if N[i>>8][3]>>4 else '') for o,i in struct.iter_unpack('<II',d[s[4]:s[4]+s[5]])]
    for nombre,v,z,i,x in N:
        if i>>4 not in(1,2) or not 0<x<0xff00 or i&15 not in(1,2): continue
        s=S[x]; v-=v&1 if i&15==2 else 0; c=d[s[4]+v:s[4]+v+z] if s[1]!=8 else b''
        yield nombre,i>>4==1,z,hashlib.md5(c+repr([(o-v,t,q) for o,t,q in R[x] if v<=o<v+z]).encode()).digest()
T=collections.defaultdict(list)
for p in sorted(O.rglob('*.o')):
    for nombre,*x in simbolos(p): T[nombre].append((p.stem,*x))
for nombre,v in sorted(T.items()):
    if len({x[3] for x in v})<2: continue
    fuertes=len({x[3] for x in v if x[1]})>1 or len({x[2] for x in v if x[1]})>1
    print(' ' if fuertes or nombre.startswith('_ZTV') else '?',nombre,*(f'{a}:{z:x}' for a,_,z,_ in v[:4]))
# clases con el mismo nombre escritas en dos sitios: aunque no choque ninguna función, dos archivos que se pasen una la verán distinta
D=collections.defaultdict(set)
for f in [*(S/'include/d').rglob('*.h'),*(S/'include/toBeSorted').rglob('*.h'),*(S/'src').rglob('*.cpp')]:
    for m in re.finditer(r'^(?:class|struct) (\w+)[^;{(]*\{(.*?)^\};',re.sub(r'/\*.*?\*/|//[^\n]*','',f.read_text(errors='ignore'),flags=re.S),re.M|re.S): D[m[1]].add((str(f.relative_to(S)),re.sub(r'\s+',' ',m[2])))
for c,v in sorted(D.items()):
    if len({x[1] for x in v})>1: print('clase',c,*(x[0] for x in sorted(v)))

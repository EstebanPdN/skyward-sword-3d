#!/usr/bin/env python3
"""convierte.py disco salida [filtro]: pasa los archivos del disco del usuario al orden de bytes de la 3DS.
Los archivos dentro de otros conservan su sitio y su tamaño; los comprimidos se abren, se convierten y se cierran."""
import collections,struct,os,pathlib,sys,traceback
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
import cine,comun,otros,pantallas,telas
import brres as modelos
from brres import brres
from vuelta import Vuelta
FUERA=('sys/','SKB/','Sound/','HomeButton2/','opening.bnr','rels','COPYDATE','REV_INFO','URL_INFO','RVZELDANP')
def dentro(b,ruta,r,U=None):
    """bytes convertidos de un archivo; apunta en r lo que no sabe hacer. U: a qué tamaño se ven las imágenes del archivo que lo lleva dentro"""
    try:
        if ruta.endswith('brresC') or ruta.endswith('.LZ') or comun.comprimido(b) and b[:4]!=b'bres' and ruta.rsplit('.',1)[-1] not in('kcl','dzb','spf','sff','endat','bti','jpn'):
            d=dentro(bytes(comun.abre(b)),ruta[:-3] if ruta.endswith('.LZ') else ruta[:-1] if ruta.endswith('brresC') else ruta,r,U); return comun.cierra(bytearray(d))
        if b[:4]==b'\x55\xaa\x38\x2d':
            v=Vuelta(b); otros.u8(v); U=pantallas.usos(b); H=[]
            for n,o,s in comun.u8(b):
                if n.endswith('g3d/stage.brres'): modelos.escenario(b[o:o+s])
            for n,o,s,e in sorted(comun.u8(b,True),key=lambda x:x[1]):
                if s: H.append((o,s,e,dentro(b[o:o+s],ruta+':'+n,r,U),n))
            if H:                                               # se vuelve a empaquetar: la PICA lee las imágenes desde múltiplos de 128
                del v.b[H[0][0]:]; struct.pack_into('<I',v.b,12,len(v.b)+-len(v.b)%128)
                for o,s,e,d,n in H:
                    v.b+=bytes(-len(v.b)%128); struct.pack_into('<2I',v.b,e+4,len(v.b),len(d)); v.b+=d
                    if len(d)>s: r.append(('crece','.'+n.rsplit('.',1)[-1],len(d)-s))
                v.b+=bytes(-len(v.b)%32)
            return bytes(v.b)
        if b[:4]==b'bres': d,o=brres(b,ruta); r+=[('otro',ruta+':'+g+'/'+n,t) for g,n,t in o]; r.append(('bien','.brres',0,None,ruta)); return bytes(d)
        x='.'+ruta.rsplit('.',1)[-1]
        if x in pantallas.F and not ruta.endswith(pantallas.FUERA):
            d,q=pantallas.F[x](b,ruta,U); r+=[('raro',ruta,m) for m in q.split('; ') if m]; r.append(('bien',x,0,None,ruta)); return d
        if x not in otros.F: r.append(('sin',ruta,b[:4])); return b
        v=Vuelta(b); otros.F[x](v); s=v.sueltos()
        r.append(('bien',x,sum(b-a for a,b in s),s[:4] if s else None,ruta)); return bytes(v.b)
    except Exception as e:
        r.append(('mal',ruta,repr(e)[:160]+' < '+' < '.join(f'{x.name}:{x.lineno}' for x in traceback.extract_tb(e.__traceback__)[-2:]))); return b
def uno(a):
    f,rel,sal=a; r=[]; o=pathlib.Path(sal or '.')/rel
    if rel=='telas.bin': # lo único que hace falta de los módulos del juego
        try:
            d=telas.telas(f.read_bytes())
            if sal: o.parent.mkdir(parents=True,exist_ok=True); o.write_bytes(d)
            return [('bien','telas',0,None,rel)]
        except Exception as e: return [('mal',rel,repr(e))]
    if not modelos.LUCES: modelos.disco(str(f)[:-len(rel)])
    if sal: o.parent.mkdir(parents=True,exist_ok=True)
    if rel.endswith('.thp'):
        try:
            if sal: cine.convierte(f,o)
            return [('bien','.thp',0,None,rel)]
        except Exception as e: return [('mal',rel,repr(e))]
    modelos.escenario(b''); d=dentro(f.read_bytes(),rel,r)
    if sal:
        t=o.with_name(o.name+'.t'); t.write_bytes(d); os.replace(t,o)
    return r
def lista(D,filtro=''): return [(f,f.relative_to(D).as_posix()) for f in sorted(D.rglob('*')) if f.is_file() and not f.relative_to(D).as_posix().startswith(FUERA) and filtro in str(f)]+[(f,'telas.bin') for f in [D/'rels.arc'] if f.is_file() and filtro in 'telas.bin']
if __name__=='__main__':
    D=pathlib.Path(sys.argv[1]); sal=None if sys.argv[2]=='-' else sys.argv[2]; L=lista(D,sys.argv[3] if len(sys.argv)>3 else '')
    C=collections.Counter(); S=collections.Counter(); M=collections.defaultdict(list); J={}; K=collections.Counter()
    with ProcessPoolExecutor(int(os.environ.get('N','6'))) as x:
        for r in x.map(uno,[(f,n,sal) for f,n in L],chunksize=1):
            for t in r:
                if t[0]=='bien': C[t[1]]+=1; S[t[1]]+=t[2]; J.setdefault(t[1],(t[3],t[4])) if t[3] else None
                elif t[0]=='crece': K[t[1]]+=t[2]
                else: M[(t[0],t[1].rsplit('.',1)[-1] if t[0]!='otro' else t[2])].append(t)
    print(len(L),'archivos;',sum(C.values()),'bien'); print(' '.join(f'{k}:{v}({S[k]})' for k,v in sorted(C.items())))
    if K: print('crecen (bytes):',dict(K))
    for k,l in M.items(): print(k,len(l),l[0])
    if os.environ.get('SUELTOS'):
        for k,j in J.items(): print(k,j)

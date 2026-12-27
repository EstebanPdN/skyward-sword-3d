#!/usr/bin/env python3
"""sonido.py disco salida [filtro]: pasa Sound/ (BRSAR y BRSTM) al orden de bytes de la 3DS, sin mover nada.
Las muestras ADPCM y las secuencias son bytes sueltos y se quedan como están; las PCM de 16 bits se giran."""
import collections,mmap,os,pathlib,struct,subprocess,sys,time
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
from vuelta import Vuelta
def cab(v,p,n): v.w(p); v.h(p+4,2); v.w(p+8); v.h(p+12,2); v.w(p+16,n)
def ref(v,p,b):                      # {cómo, tipo, -, valor}: devuelve tipo y sitio
    c,t,o=v.o[p],v.o[p+1],v.W(p+4); v.h(p+2); v.w(p+4)
    if c==0 and o: raise ValueError(f'referencia por dirección en {p:#x}')
    return t,(b+o if c else 0)
def tabla(v,p,b): n=v.W(p); v.w(p); return [ref(v,p+4+8*i,b) for i in range(n)]
def rwav(v,p):
    cab(v,p,4); i=p+v.W(p+16); d=p+v.W(p+24); v.w(i,2); v.w(d,2); w=i+8; f,n=v.o[w],v.o[w+2]; v.h(w+4); v.w(w+8,5); t=w+v.W(w+16); v.w(t,n)
    for k in range(n):
        c=w+v.W(t+4*k); v.w(c,6); a=v.W(c+4)
        if a: v.h(w+a,23)
    if f==1: v.h(d+8,(v.W(d+4)-8)//2)
    return f
def rwar(v,p,c):
    cab(v,p,4); t=p+v.W(p+16); d=p+v.W(p+24); v.w(t,2); v.w(d,2); v.w(t+8)
    for i in range(v.W(t+8)): q=t+12+12*i; _,o=ref(v,q,d); v.w(q+8); c['rwav%d'%rwav(v,o)]+=1
def inst(v,p,b):
    if v.una(p): v.w(p); v.w(p+16); [ref(v,p+20+8*i,b) for i in range(3)]
def region(v,t,p,b):
    if t in(0,4) or not p: return
    if t==1: return inst(v,p,b)
    if not v.una(p): return
    if t==2: n=v.o[p]; q=p+(n+1+3&~3)
    elif t==3: n=v.o[p+1]-v.o[p]+1; q=p+4
    else: raise ValueError(f'región {t}')
    for i in range(n): region(v,*ref(v,q+8*i,b),b)
def rbnk(v,c):
    cab(v,0,4); d=v.W(16); assert v.W(24)==0,'RBNK con ondas'; v.w(d,2)
    for t,p in tabla(v,d+8,d+8): region(v,t,p,d+8)
def rwsd(v,c):
    cab(v,0,4); d=v.W(16); assert v.W(24)==0,'RWSD con ondas'; v.w(d,2); b=d+8
    for _,w in tabla(v,b,b):
        if not w: continue
        (_,i),(_,t),(_,n)=[ref(v,w+8*k,b) for k in range(3)]
        if v.una(i): v.w(i); ref(v,i+12,b); ref(v,i+20,b)
        if t:
            for _,q in tabla(v,t,b):
                _,e=ref(v,q,b)
                for _,x in tabla(v,e,b) if e else (): v.w(x,4)
        for _,q in tabla(v,n,b): v.w(q); v.w(q+16); [ref(v,q+20+8*k,b) for k in range(3)]
def rseq(v,c):
    cab(v,0,4); d,l=v.W(16),v.W(24); v.w(d,3)
    if l:
        v.w(l,2); n=v.W(l+8); v.w(l+8,1+n)
        for i in range(n): v.w(l+8+v.W(l+12+4*i),2)
def rstm(v,c):
    cab(v,0,6); h=v.W(16); v.w(h,2); b=h+8; (_,i),(_,t),(_,n)=[ref(v,b+8*k,b) for k in range(3)]; c['rstm%d'%v.o[i]]+=1
    v.h(i+4,2); v.w(i+8,11)
    for k in range(v.o[t]): ref(v,t+4+8*k,b)
    for k in range(v.o[n]): _,x=ref(v,n+4+8*k,b); _,a=ref(v,x,b); v.h(a,23) if a and v.una(a) else 0
    a=v.W(24)
    if a: v.w(a,2); v.h(a+8,(v.W(a+4)-8)//2)
    d=v.W(32); v.w(d,2)
    if v.o[i]==1: v.h(d+8,(v.W(d+4)-8)//2)
def rsar(v,F):                       # cabecera, nombres e información; apunta en F dónde hay archivos
    cab(v,0,6); s=v.W(16); i=v.W(24)
    if s:
        b=s+8; v.w(s,2); v.w(b,5); t=b+v.W(b); v.w(t,1+v.W(t))
        for k in range(1,5):
            t=b+v.W(b+4*k); v.w(t,2)
            for j in range(v.W(t+4)): q=t+8+20*j; v.h(q,2); v.w(q+4,4)
    b=i+8; v.w(i,2); T=[ref(v,b+8*k,b)[1] for k in range(6)]
    for _,p in tabla(v,T[0],b):
        v.w(p,3); _,d=ref(v,p+12,b); t,x=ref(v,p+24,b); v.w(p+32,2); assert t==v.o[p+22],(t,v.o[p+22])
        if d and v.una(d): v.w(d)
        if t==1: v.w(x,3); v.w(x+16)
        elif t==2: v.w(x); v.h(x+4,2); v.w(x+8)
        elif t==3: v.w(x,2); v.w(x+12)
    for _,p in tabla(v,T[1],b): v.w(p,3)
    for _,p in tabla(v,T[2],b): v.w(p); v.h(p+6); v.w(p+8,2)
    E=[]
    for _,p in tabla(v,T[3],b):
        v.w(p,3); _,e=ref(v,p+12,b); _,t=ref(v,p+20,b); E.append(v.nombre(e) if e else None)
        for _,q in tabla(v,t,b) if t else (): v.w(q,2)
    for _,p in tabla(v,T[4],b):
        v.w(p,2); _,e=ref(v,p+8,b); v.w(p+16,4); _,t=ref(v,p+32,b)
        for _,q in tabla(v,t,b) if t else ():
            v.w(q,6)
            if e: F['fuera'].append(v.nombre(e)); continue
            for o,n in((v.W(p+16)+v.W(q+4),v.W(q+8)),(v.W(p+24)+v.W(q+12),v.W(q+16))):
                if n: F['dentro'].setdefault(o,n) if F['dentro'].get(o,n)==n else F['mal'].append((o,n,F['dentro'][o]))
    v.h(T[5],8); v.w(T[5]+16); F['rutas']=[e for e in E if e]
G={b'RBNK':rbnk,b'RWSD':rwsd,b'RSEQ':rseq,b'RSTM':rstm,b'RWAR':lambda v,c:rwar(v,0,c)}
def uno(a):
    f,o,partes=a; c=collections.Counter(); mal=[]
    with open(f,'rb') as i, open(o,'r+b',buffering=0) as s:
        for p,n in partes:
            i.seek(p); b=i.read(n); m=b[:4]; v=Vuelta(b)
            try: G[m](v,c)
            except Exception as e: mal.append((hex(p),m,repr(e)[:90])); continue
            c[m.decode()]+=1
            if m in(b'RBNK',b'RWSD'):
                x=[y for y in v.sueltos() if y[1]-y[0]>12]
                if x: c['sueltos '+m.decode()]+=1
            s.seek(p); s.write(v.b)
    return c,mal
if __name__=='__main__':
    D=pathlib.Path(sys.argv[1]); S=pathlib.Path(sys.argv[2]); filtro=sys.argv[3] if len(sys.argv)>3 else ''; N=int(os.environ.get('N','6')); C=collections.Counter(); tareas=[]; M=[]; fuera=set()
    for f in sorted(D.glob('Sound/**/*')):
        r=f.relative_to(D).as_posix()
        if not f.is_file() or filtro not in r: continue
        o=S/r; o.parent.mkdir(parents=True,exist_ok=True); o.unlink(missing_ok=True); subprocess.run(['cp','-c',f,o],check=True); o.chmod(0o644)
        with f.open('rb') as h: b=h.read(0x40)
        if b[:4]==b'RSTM': tareas.append((str(f),str(o),[(0,f.stat().st_size)])); continue
        assert b[:4]==b'RSAR',(r,b[:4]); i,t,fi=struct.unpack_from('>3I',b,0x18); F={'dentro':{},'fuera':[],'mal':[]}
        with f.open('rb') as h: v=Vuelta(h.read(max(i+t,struct.unpack_from('>I',b,16)[0]+struct.unpack_from('>I',b,20)[0])))
        rsar(v,F); fuera|=set(F['rutas']); M+=F['mal']
        with o.open('r+b') as h: h.write(v.b); h.seek(fi); x=f.open('rb'); x.seek(fi); h.write(struct.pack('<2I',*struct.unpack('>2I',x.read(8))))
        L=sorted(F['dentro'].items())
        for a,b in zip(L,L[1:]):
            if a[0]+a[1]>b[0]: M.append(('se pisan',r,a,b))
        tareas+=[(str(f),str(o),L[k:k+64]) for k in range(0,len(L),64)]
        C['rsar']+=1; C['sueltos rsar']+=sum(y-x for x,y in v.sueltos())
    with ProcessPoolExecutor(N) as x:
        for c,m in x.map(uno,tareas,chunksize=1): C+=c; M+=m
    print(dict(C)); print('mal:',len(M),M[:6]); print('de fuera:',len(fuera),sorted(fuera)[:3])

#!/usr/bin/env python3
"""empaqueta.py origen… salida.swd [-s]: junta los archivos convertidos en uno con índice (lo lee sistema/disco.cpp).
Un origen es una carpeta u otro contenedor; si dos tienen la misma ruta, vale el último.
-s: cambia una salida que ya existe. Los demás archivos no se mueven, y a la consola solo viajan los trozos distintos."""
import os,pathlib,struct,sys
MARCA=0x31445753; INDICE=1<<18; PASO=512   # el índice tiene sitio fijo; cada archivo empieza en un sector de la tarjeta
def indice(c):
    with open(c,'rb') as f:
        m,n,k,d=struct.unpack('<4I',f.read(16)); assert m==MARCA,c
        E=[struct.unpack('<3I',f.read(12)) for _ in range(n)]; N=f.read(k)
    return {N[a:N.index(b'\0',a)]:((d+s)*32,t) for a,s,t in E}
def origen(c):
    c=pathlib.Path(c)
    if c.is_file(): return {n:(c,s,t) for n,(s,t) in indice(c).items()}
    return {f.relative_to(c).as_posix().lower().encode():(f,0,f.stat().st_size) for f in c.rglob('*') if f.is_file() and not f.name.startswith('.')}
def redondo(x): return -(-x//PASO)*PASO
def empaqueta(origenes,salida,sobre=False):
    F={}
    for o in origenes: F.update(origen(o))
    viejo=indice(salida) if sobre else {}; assert not sobre or min((s for s,_ in viejo.values()),default=INDICE)>=INDICE,'índice sin sitio fijo: hazlo entero'
    S=dict(viejo); cambia=[]
    ocupado=sorted((s,s+redondo(t)) for n,(s,t) in S.items() if n not in F or redondo(F[n][2])<=redondo(t))
    def sitio(t): # el primer hueco donde cabe
        a=INDICE
        for i,(x,y) in enumerate(ocupado):
            if x-a>=t: break
            a=max(a,y)
        ocupado.append((a,a+t)); ocupado.sort(); return a
    for n in sorted(F,key=lambda n:(not n.startswith(b'sound/'),n)): # el sonido, que no cambia, delante
        t=F[n][2]; s=S[n][0] if n in S and redondo(t)<=redondo(S[n][1]) else sitio(redondo(t)) if sobre else None
        S[n]=(s,t); cambia.append(n)
    if not sobre:
        a=INDICE
        for n in cambia: S[n]=(a,S[n][1]); a+=redondo(S[n][1])
    N=sorted(S); nombres=b''; E=b''
    for n in N: E+=struct.pack('<3I',len(nombres),(S[n][0]-INDICE)//32,S[n][1]); nombres+=n+b'\0'
    nombres+=b'\0'*(-len(nombres)%4); cab=struct.pack('<4I',MARCA,len(N),len(nombres),INDICE//32)+E+nombres; assert len(cab)<=INDICE
    fin=max(s+redondo(t) for s,t in S.values())
    if fin>=1<<32: sys.exit('más de 4 GB: no cabe en una tarjeta FAT32')
    escritos=0
    with open(salida,'r+b' if sobre else 'wb') as o:
        o.write(cab+b'\0'*(INDICE-len(cab)))
        for n in cambia:
            f,s,t=F[n]; a,_=S[n]
            with open(f,'rb') as i: i.seek(s); b=i.read(t)
            if sobre: o.seek(a); 
            if sobre and viejo.get(n)==(a,t) and o.read(t)==b: continue
            o.seek(a); o.write(b+b'\0'*(-len(b)%PASO)); escritos+=1
        o.truncate(fin)
    return len(N),fin,escritos
if __name__=='__main__':
    a=[x for x in sys.argv[1:] if x!='-s']; print('%d archivos, %d bytes, %d escritos'%empaqueta(a[:-1],a[-1],'-s' in sys.argv))

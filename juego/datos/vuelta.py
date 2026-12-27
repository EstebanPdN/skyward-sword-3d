"""Da la vuelta a los números de un archivo de la Wii sin moverlos. Los valores se leen siempre del original y cada byte
se toca una sola vez: si algo se pide dos veces, es que el formato está mal entendido y se avisa."""
import struct
class Vuelta:
    def __init__(s,b): s.o=bytes(b); s.b=bytearray(b); s.m=bytearray(len(b)); s.u=set(); s.c={}
    def W(s,p): return int.from_bytes(s.o[p:p+4],'big')
    def s(s,p): return int.from_bytes(s.o[p:p+4],'big',signed=True)
    def H(s,p): return int.from_bytes(s.o[p:p+2],'big')
    def f(s,p): return struct.unpack_from('>f',s.o,p)[0]
    def una(s,p):                       # la primera vez que se llega a un sitio
        if p in s.u: return False
        s.u.add(p); return True
    def toca(s,p): return s.m[p]
    def marca(s,p,e,k):
        if p<0 or e>len(s.b): raise ValueError(f'fuera del archivo: {p:#x}..{e:#x} de {len(s.b):#x}')
        if s.m.find(1,p,e)>=0: raise ValueError(f'dos veces: {p:#x}..{e:#x} (ya estaba {s.m.find(1,p,e):#x})')
        s.m[p:e]=b'\1'*(e-p)
    def w(s,p,n=1):
        e=p+4*n; s.marca(p,e,4); o=s.o; b=s.b
        b[p:e:4],b[p+1:e:4],b[p+2:e:4],b[p+3:e:4]=o[p+3:e:4],o[p+2:e:4],o[p+1:e:4],o[p:e:4]
    def h(s,p,n=1): e=p+2*n; s.marca(p,e,2); s.b[p:e:2],s.b[p+1:e:2]=s.o[p+1:e:2],s.o[p:e:2]
    def q(s,p): s.marca(p,p+8,8); s.b[p:p+8]=s.o[p:p+8][::-1]
    def nombre(s,p): return s.o[p:s.o.index(0,p)].decode('cp932','replace')
    def cadena(s,p):                    # nombre con su largo delante
        if p not in s.c:
            n=s.W(p-4)
            if p-4>=0 and n<512 and s.o[p+n:p+n+1]==b'\0': s.w(p-4)
            s.c[p]=s.nombre(p)
        return s.c[p]
    def sueltos(s,crudo=()):            # sitios sin tocar que no son cero, para revisar un formato
        r=[]; p=0; n=len(s.b)
        while p<n:
            if s.m[p] or not s.o[p]: p+=1; continue
            q=p
            while q<n and not s.m[q]: q+=1
            r.append((p,q)); p=q
        return r

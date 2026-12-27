"""BRRES del disco para la 3DS. Primero los números pasan a su orden de bytes sin mover nada de sitio; luego libbrres
(convert/src/brres_native.cpp) deja en el sitio de las listas de dibujo y las texturas de la Wii las mallas, los aspectos y
las imágenes de la PICA. `python3 brres.py` solo hace la biblioteca."""
import ctypes,os,pathlib,struct,subprocess
import comun
from vuelta import Vuelta
J=pathlib.Path(__file__).resolve().parent.parent; C=J.parent/'convert/src'; LIB=J.parent/'build/juego/libbrres.dylib'; HECHOS=LIB.with_name('aspectos_mac.bin')
FUENTES=[C/f'{n}.cpp' for n in 'brres_native native_model native_image etc1 image triangles look look_check'.split()]
CABECERAS=[C/'brres_reader.hpp',J/'nativo/include/port/modelo.hpp',J/'gpu/material.hpp',*(J.parent/'render/include/render').glob('*.h*')]
OPCIONES=['-std=c++20','-O2','-ffp-contract=off','-shared','-fvisibility=hidden','-Wall','-Wextra','-Wl,-dead_strip,-undefined,dynamic_lookup','-I',str(J.parent/'render/include')]
def hazla():
    M=[f for f in FUENTES+CABECERAS if f.exists()]             # en la aplicación va la biblioteca hecha, sin fuentes ni compilador
    if LIB.exists() and (not M or LIB.stat().st_mtime>max(f.stat().st_mtime for f in M)): return
    # Los aspectos ya resueltos se guardan entre una vez y otra; dejan de valer si cambia quien los resuelve
    if HECHOS.exists() and any(f.stat().st_mtime>HECHOS.stat().st_mtime for f in M if f.name in('look.cpp','look.hpp','material.hpp','native_format.h')): HECHOS.unlink()
    t=LIB.with_name(f'libbrres.{os.getpid()}.dylib'); subprocess.run(['clang++',*OPCIONES,*map(str,FUENTES),'-o',str(t)],check=True); os.replace(t,LIB)
hazla(); os.environ.setdefault('SW_ASPECTOS',str(HECHOS)); L=ctypes.CDLL(str(LIB)); L.brres_nativo.restype=ctypes.c_long
L.brres_nativo.argtypes=[ctypes.c_char_p,ctypes.c_long,ctypes.c_void_p,ctypes.c_long,ctypes.c_char_p,ctypes.c_char_p,ctypes.c_char_p,ctypes.c_long]
L.brres_escenario.argtypes=[ctypes.c_char_p,ctypes.c_long]; L.brres_escenario.restype=None
def escenario(b): L.brres_escenario(bytes(b),len(b)) # las imágenes comunes del escenario: con ellas se elige de cuál prescinde lo que no cabe
LUCES=b''                             # nombres de las imágenes en las que el juego pinta sus mapas de luz
SUELTOS=b'SailT\nSandDownA\nSandDownB\nF301_5Sand\nD301SandDown\nFlagA\nFlagB\nBigSail'   # modelos cuyos vértices mueve el juego (d_a_obj_sail, d_a_obj_desert, d_a_obj_flag)
def sueltos(ruta): return SUELTOS+b'\nmodel0' if '/Desert.arc:' in ruta else SUELTOS
def disco(D):
    """lee del disco los nombres de los mapas de luz"""
    global LUCES
    try: b=(pathlib.Path(D)/'Object/System.arc').read_bytes(); m=next(b[o:o+s] for n,o,s in comun.u8(b) if n.endswith('default.blmap'))
    except (OSError,StopIteration): return
    r=[]; i=m.find(b'LTEX')
    while i>=0: r.append(m[i+0x14:i+0x34].split(b'\0')[0]); i=m.find(b'LTEX',i+4)
    LUCES=b'\n'.join(r)
def nativo(b,le,ruta=''):
    """el mismo archivo, ya en su orden de bytes, con lo de la PICA dentro"""
    sala=len(le)*6+(1<<20); d=ctypes.create_string_buffer(bytes(le),sala); t=ctypes.create_string_buffer(400)
    n=L.brres_nativo(bytes(b),len(b),d,sala,LUCES,sueltos(ruta),t,400)
    if n<0: raise ValueError(t.value.decode('utf8','replace'))
    return bytearray(d.raw[:n])
def anmdata(v,o,const):               # f32 constante o desplazamiento a claves {frame, valor, pendiente}
    v.w(o)
    if const: return
    k=o+v.s(o)
    if v.una(k): n=v.H(k); v.h(k,1); v.w(k+4,1+3*n)
def dic(v,o,cadena=True):
    """da la vuelta a un diccionario y devuelve [(nombre, dato)]"""
    n=v.W(o+4); r=[]
    if not v.una(o): return [(v.nombre(o+v.W(o+8+16*i+8)),o+v.W(o+8+16*i+12)) for i in range(1,n+1)]
    v.w(o,2)
    for i in range(n+1):
        e=o+8+16*i; v.h(e,4); v.w(e+8,2); s,d=v.W(e+8),v.W(e+12)
        if i: r.append((v.cadena(o+s) if s else '',o+d))
    return r
def nombre(v,b,o):                    # campo con el sitio de un nombre
    v.w(o); s=v.s(o)
    if s: v.cadena(b+s)
def usuario(v,o):
    if not v.una(o): return
    v.w(o)
    for _,d in dic(v,o+4):
        if not v.una(d): continue
        v.w(d,6); q,n,t,s=v.W(d+4),v.W(d+8),v.W(d+12),v.W(d+16)
        if s: v.cadena(d+s)
        if q:
            if t<2:
                if v.una(d+q): v.w(d+q,n)
            else:
                for i in range(n): v.cadena(d+q) if i==0 else None
def vertices(v,o,tipo):
    if not v.una(o): return
    v.w(o,7); a=v.W(o+8); nombre_=v.W(o+12); v.h(o+0x1E); v.cadena(o+nombre_) if nombre_ else None
    if tipo=='fv': v.h(o+0x14) if not v.toca(o+0x14) else None; return
    if tipo in('pos','tc'): v.w(o+0x20,6 if tipo=='pos' else 4)
    if tipo=='fp': v.w(o+0x20,2)
    n=v.H(o+0x1E); t=v.W(o+0x18); st=v.b[o+(0x1C if tipo=='clr' else 0x1D)]
    if tipo=='clr':
        if t in(0,3) and st==2: v.h(o+a,n)
        return
    if t in(2,3): v.h(o+a,n*st//2)
    elif t==4: v.w(o+a,n*st//4)
def mdl(v,o):
    v.w(o,0x13); v.w(o+0x4C,8); v.w(o+0x4C+0x24,7); nm=v.W(o+0x48); v.cadena(o+nm) if nm else None
    i=o+0x4C; op=v.W(i+0x18); m=v.W(i+0x24)
    if op: v.cadena(i+op)
    if m: v.w(i+m,1+v.W(i+m))
    D=[v.W(o+0x10+4*k) for k in range(14)]
    if D[0]: dic(v,o+D[0])                                     # órdenes de huesos: bytes
    if D[1]:
        for _,n in dic(v,o+D[1]):
            v.w(n,0x34); s,u=v.W(n+8),v.W(n+0x6C); v.cadena(n+s) if s else None; usuario(v,n+u) if u else None
    for k,t in((2,'pos'),(3,'nrm'),(4,'clr'),(5,'tc'),(6,'fv'),(7,'fp')):
        if D[k]:
            for _,n in dic(v,o+D[k]): vertices(v,n,t)
    if D[8]:
        for _,n in dic(v,o+D[8]):
            v.w(n,5); v.w(n+0x18); s=v.W(n+8); v.cadena(n+s) if s else None
            v.w(n+0x28,6); v.w(n+0x40,1); t,nt,fu,us=v.W(n+0x2C),v.W(n+0x30),v.W(n+0x34),v.W(n+0x38)
            v.w(n+0x44,(0x1A8-0x44)//4); v.w(n+0x1A8,42)
            for j in range(8): v.w(n+0x250+0x34*j+4,12)
            for j in range(2): c=n+0x3F0+0x14*j; v.w(c); v.w(c+12,2)
            for j in range(t):
                e=n+nt+0x34*j
                if v.una(e):
                    v.w(e,12); a,b=v.W(e),v.W(e+4); v.cadena(e+a) if a else None; v.cadena(e+b) if b else None
            if fu and v.una(n+fu): v.w(n+fu,5)
            if us: usuario(v,n+us)
    if D[9]:
        for _,n in dic(v,o+D[9]):
            if v.una(n): v.w(n,3)
    if D[10]:
        for _,n in dic(v,o+D[10]):
            if not v.una(n): continue
            v.w(n,18); v.h(n+0x48,14); v.w(n+0x64); s,ms=v.W(n+0x38),v.W(n+0x64); v.cadena(n+s) if s else None
            if ms and v.una(n+ms): c=v.W(n+ms); v.w(n+ms); v.h(n+ms+4,c)
    for k in(11,12):
        if D[k]:
            for _,n in dic(v,o+D[k]):
                if v.una(n): v.w(n,1+2*v.W(n))
    if D[13]: usuario(v,o+D[13])
def tex(v,o):
    v.w(o,7); v.h(o+0x1C,2); v.w(o+0x20,6); [v.cadena(o+v.W(o+k)) for k in(0x14,0x30) if v.W(o+k)]; u=v.W(o+0x34); usuario(v,o+u) if u and v.W(o+8)>=3 else None
def plt(v,o):
    v.w(o,7); v.h(o+0x1C,2); v.w(o+0x20,2); [v.cadena(o+v.W(o+k)) for k in(0x14,0x20) if v.W(o+k)]; v.h(o+v.W(o+0x10),v.H(o+0x1C))
def cabeza(v,o,n,nomb,usu,info): # n palabras; nomb: sitios de nombre y ruta
    v.w(o,n); [v.cadena(o+v.W(o+k)) for k in nomb if v.W(o+k)]
    u=v.W(o+usu)
    if u: usuario(v,o+u)
def chr_(v,o):
    cabeza(v,o,8,(0x18,0x1C),0x14,0x20); v.h(o+0x20,2); v.w(o+0x24,2); nf=v.H(o+0x20)
    for _,n in dic(v,o+v.W(o+0x10)):
        if not v.una(n): continue
        v.w(n,2); f=v.W(n+4); s=v.W(n); v.cadena(n+s) if s else None; p=n+8
        def eje(fmt,const,cv):
            nonlocal p
            v.w(p)
            if fmt and not const:
                k=n+v.s(p)
                if v.una(k):
                    if cv:                                      # un valor por imagen
                        if fmt==4: v.w(k,2)
                        elif fmt==5: v.w(k,2); v.h(k+8,nf+1)
                        else: v.w(k,nf+1)
                    else:
                        c=v.H(k); v.h(k,1); v.w(k+4)
                        if fmt==1: v.w(k+8,2+c)
                        elif fmt==2: v.w(k+8,2); v.h(k+16,3*c)
                        else: v.w(k+8,3*c)
            p+=4
        if f>>22&1:
            m=f>>25&3
            for a in range(1 if f>>4&1 else 3): eje(m,f>>(13+a)&1,False)
        if f>>23&1:
            m=f>>27&7
            for a in range(3): eje(m,f>>(16+a)&1,m>=4)
        if f>>24&1:
            m=f>>30&3
            for a in range(3): eje(m,f>>(19+a)&1,False)
def clr(v,o):
    cabeza(v,o,8,(0x18,0x1C),0x14,0x20); v.h(o+0x20,2); v.w(o+0x24); nf=v.H(o+0x20)
    for _,n in dic(v,o+v.W(o+0x10)):
        if not v.una(n): continue
        v.w(n,2); s,f=v.W(n),v.W(n+4); v.cadena(n+s) if s else None; p=n+8
        for _ in range(16):
            if f&1:
                v.w(p,2)
                if not f&2:
                    k=p+4+v.s(p+4)
                    if v.una(k): v.w(k,nf+1)
                p+=8
            f>>=2
def srt(v,o):
    cabeza(v,o,8,(0x18,0x1C),0x14,0x20); v.h(o+0x20,2); v.w(o+0x24,2)
    for _,n in dic(v,o+v.W(o+0x10)):
        if not v.una(n): continue
        v.w(n,3); s,f,g=v.W(n),v.W(n+4),v.W(n+8); v.cadena(n+s) if s else None
        for i in range(bin(f).count('1')+bin(g).count('1')):
            v.w(n+12+4*i); t=n+v.W(n+12+4*i)
            if not v.una(t): continue
            v.w(t); h=v.W(t); p=t+4
            for hay,c in((not h&2,5),(not h&2 and not h&16,6),(not h&4,7),(not h&8,8),(not h&8,9)):
                if hay: anmdata(v,p,h>>c&1); p+=4
def pat(v,o):
    cabeza(v,o,12,(0x28,0x2C),0x24,0x30); v.h(o+0x30,4); v.w(o+0x38); nt,np=v.H(o+0x34),v.H(o+0x36)
    for a,n in((v.W(o+0x14),nt),(v.W(o+0x18),np)):
        for i in range(n): v.w(o+a+4*i); v.cadena(o+a+v.W(o+a+4*i))
    v.w(o+v.W(o+0x1C),nt); v.w(o+v.W(o+0x20),np)
    for _,n in dic(v,o+v.W(o+0x10)):
        if not v.una(n): continue
        v.w(n,2); s,f=v.W(n),v.W(n+4); v.cadena(n+s) if s else None; p=n+8
        for _ in range(8):
            if f&1:
                if f&2: v.h(p,2)
                else:
                    v.w(p); k=n+v.W(p)
                    if v.una(k):
                        c=v.H(k); v.h(k); v.w(k+4)
                        for i in range(c): v.w(k+8+8*i); v.h(k+12+8*i,2)
                p+=4
            f>>=4
def vis(v,o):
    cabeza(v,o,8,(0x18,0x1C),0x14,0x20); v.h(o+0x20,2); v.w(o+0x24); nf=v.H(o+0x20)
    for _,n in dic(v,o+v.W(o+0x10)):
        if not v.una(n): continue
        v.w(n,2); s=v.W(n); v.cadena(n+s) if s else None
        if not v.W(n+4)&2: v.w(n+8,(nf+32)//32)
def shp(v,o):
    cabeza(v,o,9,(0x1C,0x20),0x18,0x24); v.h(o+0x24,2); v.w(o+0x28); a=o+v.W(o+0x14)
    for i in range(v.H(o+0x26)): v.w(a+4*i); v.cadena(a+v.W(a+4*i))
    for _,n in dic(v,o+v.W(o+0x10)):
        if not v.una(n): continue
        v.w(n,2); v.h(n+8,2); v.w(n+12,2); c=v.H(n+10); s=v.W(n+4); v.cadena(n+s) if s else None; v.h(n+v.W(n+0x10),c); f=v.W(n+12)
        for i in range(c): anmdata(v,n+0x14+4*i,f>>i&1)
def scn(v,o):
    cabeza(v,o,13,(0x2C,0x30),0x28,0x34); v.h(o+0x34,2); v.w(o+0x38); v.h(o+0x3C,5); nf=v.H(o+0x34)
    def color(p,const):
        v.w(p)
        if not const:
            k=p+v.s(p)
            if v.una(k): v.w(k,nf+1)
    for g,d in dic(v,o+v.W(o+0x10)):
        for _,n in dic(v,d):
            if not v.una(n): continue
            v.w(n,5); s=v.W(n+8); v.cadena(n+s) if s else None
            if g.startswith('LightSet'):
                v.w(n+0x14); a=v.W(n+0x14); v.cadena(n+a) if a else None; v.h(n+0x18); q=v.b[n+0x1A]
                for i in range(8): v.w(n+0x1C+4*i); e=v.s(n+0x1C+4*i); v.cadena(n+e) if e and i<q else None
                if v.W(n)>=0x4C: v.h(n+0x3C,8)
            elif g.startswith('AmbLight'): v.w(n+0x14); color(n+0x18,v.W(n+0x14)>>31)
            elif g.startswith('Lights'):
                v.w(n+0x14,3); f=v.W(n+0x1C); v.w(n+0x20)
                if not f>>23&1:
                    k=n+0x20+v.s(n+0x20)
                    if v.una(k): v.w(k,(nf+32)//32)
                for p,c in((0x24,19),(0x28,20),(0x2C,21),(0x34,24),(0x38,25),(0x3C,26),(0x44,28),(0x48,29),(0x50,27),(0x58,31)): anmdata(v,n+p,f>>c&1 or v.W(n+p)==0)
                color(n+0x30,f>>22&1); v.w(n+0x40); v.w(n+0x4C); color(n+0x54,f>>30&1 or v.W(n+0x54)==0)
            elif g.startswith('Fog'): v.w(n+0x14,2); f=v.W(n+0x14); anmdata(v,n+0x1C,f>>29&1); anmdata(v,n+0x20,f>>30&1); color(n+0x24,f>>31)
            elif g.startswith('Camera'):
                v.w(n+0x14,3); f=v.W(n+0x18)
                for p,c in((0x20,17),(0x24,18),(0x28,19),(0x2C,20),(0x30,21),(0x34,22),(0x38,29),(0x3C,30),(0x40,31),(0x44,25),(0x48,26),(0x4C,27),(0x50,28),(0x54,23),(0x58,24)): anmdata(v,n+p,f>>c&1 or v.W(n+p)==0)
            else: raise ValueError('SCN0 '+g)
T={b'MDL0':mdl,b'TEX0':tex,b'PLT0':plt,b'CHR0':chr_,b'CLR0':clr,b'SRT0':srt,b'PAT0':pat,b'VIS0':vis,b'SHP0':shp,b'SCN0':scn}
def rasd(v,o):                        # sonidos de una animación
    v.w(o); v.h(o+4,2); v.w(o+8); v.h(o+12,2); v.w(o+16); d=o+v.W(o+16); v.w(d,3); v.w(d+16); b=d+8; t=b+v.W(d+16); v.w(t)
    for i in range(v.W(t)):
        e=t+4+20*i; v.w(e,2); v.w(e+16); k=b+v.W(e+16)
        if v.una(k): v.w(k,2); v.w(k+12); v.w(k+20,3)
def brres(b,ruta=''):
    """(bytes convertidos, [lo que no se sabe convertir])"""
    v=Vuelta(b); assert b[:4]==b'bres'; v.w(0); v.h(4,2); v.w(8); v.h(12,2); r=v.H(12); v.w(r,2)
    otros=[]; sitios=set(); dentro=[]
    for g,d in dic(v,r+8):
        for i,(n,f) in enumerate(dic(v,d)):
            t=bytes(b[f:f+4]); sitios.add(f)
            if not v.una(f): continue
            if t in T: T[t](v,f)
            elif t==b'RASD': rasd(v,f)
            elif n.endswith('.bti'): import otros as o; o.timg(v,f)
            elif comun.comprimido(b[f:f+16]): dentro.append((d+8+16*(i+1)+12,d,f,n))
            else: otros.append((g,n,t))
    if not os.environ.get('SIN_NATIVO'):
        try: v.b=nativo(b,v.b,ruta)
        except ValueError as e: otros.append(('sin convertir a la PICA',str(e),b''))
    if dentro:
        S=sorted(sitios|{min([p-4 for p in v.c]+[len(b)])}); fin=len(b)
        for e,d,f,n in dentro:
            x=comun.abre(b[f:fin]); y,o=brres(bytes(x),ruta) if x[:4]==b'bres' else (x,[(n,'',bytes(x[:4]))]); otros+=o; z=comun.cierra(bytearray(y))
            hueco=min([s for s in S if s>f],default=fin)-f
            if len(z)<=hueco: v.b[f:f+len(z)]=z
            else:
                v.b+=bytes(-len(v.b)%32); p=len(v.b); v.b+=z; struct.pack_into('<I',v.b,e,p-d)
        v.b+=bytes(-len(v.b)%32); struct.pack_into('<I',v.b,8,len(v.b))
    return v.b,otros

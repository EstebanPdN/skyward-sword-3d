"""Las pantallas del juego (menús, textos, medidores) para la 3DS: materiales, imágenes y letras en el formato de la PICA.
convierte.py llama aquí con cada .brlyt, .tpl y .brfnt; las cuentas largas las hace pantallas.cpp (liblyt.dylib)."""
import collections,ctypes,math,os,pathlib,struct,subprocess
import comun,otros
from vuelta import Vuelta
J=pathlib.Path(__file__).resolve().parent.parent; C=J.parent/'convert/src'; LIB=J.parent/'build/juego/liblyt.dylib'
FUENTES=[J/'datos/pantallas.cpp']+[C/f for f in('look.cpp','look_check.cpp','image.cpp','etc1.cpp')]
CABECERAS=[J/'nativo/include/port/pantalla.hpp',J.parent/'render/include/render/native_format.h',J.parent/'render/include/render/hand.hpp']
def hazla():
    M=[f for f in FUENTES+CABECERAS if f.exists()]         # en la aplicación va la biblioteca hecha, sin fuentes ni compilador
    if LIB.exists() and (not M or LIB.stat().st_mtime>max(f.stat().st_mtime for f in M)): return
    t=LIB.with_name(f'liblyt.{os.getpid()}.dylib')
    subprocess.run(['clang++','-O2','-std=c++20','-shared','-fvisibility=hidden','-ffp-contract=off','-I',J.parent/'render/include',*FUENTES,'-o',t],check=True); os.replace(t,LIB)
hazla(); L=ctypes.CDLL(str(LIB))
class Uso(ctypes.Structure): _fields_=[('x',ctypes.c_float),('y',ctypes.c_float),('guarda',ctypes.c_float),('s',ctypes.c_uint8),('t',ctypes.c_uint8)]
class Fuente(ctypes.Structure): _fields_=[(n,ctypes.c_uint32) for n in('hoja','hojas','formato','columnas','filas','ancho','alto','x','y','letras')]
for f in('lyt_materiales','lyt_tpl','lyt_letras','lyt_mira'): getattr(L,f).restype=ctypes.c_long
L.lyt_materiales.argtypes=[ctypes.c_char_p,ctypes.c_long,ctypes.c_void_p,ctypes.c_long,ctypes.c_char_p,ctypes.c_long]
L.lyt_tpl.argtypes=[ctypes.c_char_p,ctypes.c_long,ctypes.POINTER(Uso),ctypes.c_void_p,ctypes.c_long,ctypes.c_char_p,ctypes.c_long]
L.lyt_letras.argtypes=[ctypes.c_char_p,ctypes.POINTER(Fuente),ctypes.POINTER(ctypes.c_float),ctypes.c_int,ctypes.c_uint32,ctypes.c_void_p,ctypes.c_long,ctypes.c_char_p,ctypes.c_long]
L.lyt_mira.argtypes=[ctypes.c_char_p,ctypes.c_void_p,ctypes.c_long]
PX,PY,AJUSTE=400/608,240/456,608/760  # píxeles de la pantalla por unidad del lienzo del juego, y lo que encoge a lo ancho lo que no debe deformarse
def llama(f,cabe,*a):
    d=ctypes.create_string_buffer(cabe); q=ctypes.create_string_buffer(65536); n=f(*a,d,cabe,q,len(q))
    if n<0: raise ValueError(q.value.decode('utf8','replace') or 'no cabe')
    return d.raw[:n],q.value.decode('utf8','replace')

# ---- A qué tamaño y con qué bordes se ve cada imagen: lo dicen los .brlyt que están en su mismo archivo ----
def usos(b):
    """{nombre de la imagen: [píxeles por texel a lo ancho, a lo alto, borde s, borde t]} de un U8 de la Wii"""
    A={n.rsplit('/',1)[-1].lower():(o,s) for n,o,s in comun.u8(b)}; U={}
    tam={n:struct.unpack_from('>2H',b,o+struct.unpack_from('>I',b,o+struct.unpack_from('>I',b,o+8)[0])[0])[::-1] for n,(o,s) in A.items() if n.endswith('.tpl') and s>=12 and b[o:o+4]==b'\0\x20\xaf\x30'}
    for n,(o,s) in A.items():
        if n.endswith('.brlyt'):
            try: _pantalla(b[o:o+s],tam,U)
            except (struct.error,IndexError): pass
    # las imágenes que una animación pone en lugar de otra se ven como las demás de esa animación
    for n,(o,s) in A.items():
        if n.endswith('.brlan'):
            l=[x for x in _animadas(b[o:o+s]) if x in tam]; c=[(U[x],tam[x]) for x in l if x in U]
            if c:                                     # ocupan el mismo sitio, aunque la del .brlyt sea un punto de relleno
                ancho,alto=max(u[0]*t[0] for u,t in c),max(u[1]*t[1] for u,t in c)
                for x in l: U.setdefault(x,[ancho/tam[x][0],alto/tam[x][1],c[0][0][2],c[0][0][3]])
    return U
def _animadas(b):
    p=struct.unpack_from('>H',b,12)[0]
    for _ in range(struct.unpack_from('>H',b,14)[0]):
        t,z=struct.unpack_from('>4sI',b,p)
        if t==b'pai1': n=struct.unpack_from('>H',b,p+12)[0]; return [b[p+20+x:].split(b'\0')[0].decode('latin1').lower() for x in struct.unpack_from(f'>{n}I',b,p+20)]
        p+=z
    return []
def _pantalla(b,tam,U):
    W=lambda p:struct.unpack_from('>I',b,p)[0]; H=lambda p:struct.unpack_from('>H',b,p)[0]; F=lambda p,n:struct.unpack_from(f'>{n}f',b,p)
    p=H(12); tex=[]; mat=0; pila=[]; act=(1.,1.,False)
    def ve(m,ex,ey,q,giro):                           # una superficie de ex x ey píxeles con las coordenadas q
        m=mat+W(mat+12+4*m); f=W(m+0x3C); k=m+0x40; nt=f&15; ns=f>>4&15; g=k+4*nt+20*ns
        for i in range(nt):
            nom=tex[H(k+4*i)].lower()
            if nom not in tam: continue
            es=et=1.
            if i<(f>>8&15) and b[g+4*i+2] not in(60,) and (b[g+4*i+2]-30)//3<ns: _,_,r,es,et=F(k+4*nt+20*((b[g+4*i+2]-30)//3),5); giro=giro or r%180>1
            w,h=tam[nom]; ds=max(abs(q[2]-q[0]),abs(q[6]-q[4]),abs(q[4]-q[0]),abs(q[6]-q[2]))*abs(es or 1)*w; dt=max(abs(q[5]-q[1]),abs(q[7]-q[3]),abs(q[3]-q[1]),abs(q[7]-q[5]))*abs(et or 1)*h
            x,y=abs(ex)/max(ds,.01),abs(ey)/max(dt,.01)
            if giro: x=y=max(x,y)
            u=U.setdefault(nom,[0.,0.,0,0]); u[0]=max(u[0],x); u[1]=max(u[1],y); u[2]=max(u[2],b[k+4*i+2]&3); u[3]=max(u[3],b[k+4*i+3]&3)
    ENTERA=(0,0,1,0,0,1,1,1)
    for _ in range(H(14)):
        t=b[p:p+4]; z=W(p+4)
        if t==b'txl1': tex=[b[p+12+W(p+12+8*i):].split(b'\0')[0].decode('latin1') for i in range(H(p+8))]
        elif t==b'mat1': mat=p
        elif t in(b'pan1',b'pic1',b'txt1',b'wnd1',b'bnd1'):
            r=F(p+0x30,3); sx,sy,w,h=F(p+0x3C,4); X,Y,g=pila[-1] if pila else (1.,1.,False); g=g or r[2]%180>1
            act=(X*(sx or 1)*(AJUSTE if b[p+8]&4 else 1),Y*(sy or 1),g); x,y=act[0]*PX,act[1]*PY
            if t==b'pic1': n=b[p+0x5E]; ve(H(p+0x5C),w*x,h*y,F(p+0x60,8) if n else ENTERA,g)
            if t==b'wnd1':
                c=p+W(p+0x60); n=b[c+18]; ve(H(c+16),w*x,h*y,F(c+20,8) if n else ENTERA,g); r=p+W(p+0x64)
                for i in range(b[p+0x5C]):            # los marcos van texel a unidad
                    m=H(p+W(r+4*i)); k=mat+W(mat+12+4*m)
                    if W(k+0x3C)&15 and tex[H(k+0x40)].lower() in tam: q=tam[tex[H(k+0x40)].lower()]; ve(m,q[0]*x,q[1]*y,ENTERA,g)
        elif t==b'pas1': pila.append(act)
        elif t==b'pae1': pila.pop()
        p+=z

# ---- Cada clase de archivo: bytes de la Wii -> (bytes del port, aviso) ----
def brlyt(b,nombre,U):
    v=Vuelta(b); otros.rlyt(v); s=bytearray(v.b[:struct.unpack_from('>H',b,12)[0]]); que=''; p=len(s)
    for _ in range(struct.unpack_from('>H',b,14)[0]):
        t,z=struct.unpack_from('>4sI',b,p)
        if t==b'mat1': d,que=llama(L.lyt_materiales,z*4+65536,b[p:p+z],z); s+=d
        else: s+=v.b[p:p+z]
        p+=z
    struct.pack_into('<I',s,8,len(s)); return bytes(s),que
def tpl(b,nombre,U):
    n=struct.unpack_from('>I',b,4)[0]; u=U.get(nombre.rsplit('/',1)[-1].lower()) if U else None
    # Los lados son potencias de 2. Lo pequeño (iconos, botones) lleva al menos 1.3 texels por píxel de la pantalla, o sus líneas finas se borran al
    # caer entre dos píxeles; lo grande, uno, y hasta un décimo menos si así cabe en la mitad de memoria. Sin saber dónde se ve: a tamaño natural del
    # juego. Los degradados y los puntos se dejan enteros
    x,y,s,t=u if u else (.55,.55,0,0); us=(Uso*n)()
    for i in range(n):
        h,w=struct.unpack_from('>2H',b,struct.unpack_from('>I',b,struct.unpack_from('>I',b,8)[0]+8*i)[0]); g=1.3 if max(w*min(x,1),h*min(y,1))<=96 else .9
        us[i]=Uso(max(x,.3) if w>16 else max(x,1.),max(y,.3) if h>16 else max(y,1.),g,s,t)
    return llama(L.lyt_tpl,len(b)*8+n*(1<<21)+4096,b,len(b),us)
ESCALAS=(.32,.425,.56)   # texels del port por texel de la fuente: así se ven en la pantalla los botones y rótulos, los mensajes y los títulos grandes
def brfnt(b,nombre,U):
    v=Vuelta(b); otros.rfnt(v); d=v.b; p=struct.unpack_from('>H',b,12)[0]; punteros=[]; g=None; letras=0
    for _ in range(struct.unpack_from('>H',b,14)[0]):
        t,z=struct.unpack_from('>4sI',b,p); q=p+8
        if t==b'FINF': punteros+=[q+8,q+12,q+16]
        elif t==b'TGLP': g=q; hoja,n,f,c,l,w,h,de=struct.unpack_from('>I6HI',b,q+4); cx,cy=b[q],b[q+1]
        elif t in(b'CWDH',b'CMAP'): punteros.append(q+4 if t==b'CWDH' else q+8); letras=max(letras,struct.unpack_from('>H',b,q+2)[0]+1) if t==b'CWDH' else letras
        p+=z
    quita=hoja*n; corta=lambda x:x if x<=de else x-quita
    for x in punteros:
        y=struct.unpack_from('<I',d,x)[0]
        if y: struct.pack_into('<I',d,x,corta(y))
    s=bytearray(d[:de]+d[de+quita:]); s+=bytes(-len(s)%32)
    e,que=llama(L.lyt_letras,1<<23,b[de:de+quita],ctypes.byref(Fuente(hoja,n,f&0x7FFF,c,l,w,h,cx,cy,min(letras or 1<<30,n*c*l))),(ctypes.c_float*3)(*ESCALAS),3,len(s)); struct.pack_into('<I',s,g+20,len(s)); struct.pack_into('<H',s,g+8,3)
    struct.pack_into('<I',s,g-8+4,struct.unpack_from('<I',s,g-8+4)[0]-quita); s+=e; struct.pack_into('<I',s,8,len(s)); return bytes(s),que
F={'.brlyt':brlyt,'.tpl':tpl,'.brfnt':brfnt}
FUERA=('saveBanner.tpl',)            # el dibujo de la partida en el menú de la Wii: lo lee el juego, no la GPU
def mira(b,en):
    """(ancho, alto, RGBA de arriba abajo) de una imagen del port, desde su registro: para comprobar en el Mac"""
    d=ctypes.create_string_buffer(1<<22); n=L.lyt_mira(bytes(b[en:]),d,len(d)); w,h=n&0xFFFF,n>>16; return w,h,d.raw[:4*w*h]

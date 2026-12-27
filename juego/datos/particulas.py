"""Partículas (JPC): los números dan la vuelta como siempre (otros.jpc) y las imágenes pasan al formato del PICA.
Cada bloque de imagen se queda en sus 0x40 bytes, con un native::Image donde estaba la cabecera de la Wii; los píxeles van
todos juntos detrás del último bloque, cada imagen en un múltiplo de 128 desde el principio del archivo, y al final sobran 96 bytes:
el juego carga el archivo en un múltiplo de 32 y, si no lo es de 128, corre los píxeles esos bytes (JPAResourceLoader)."""
import functools,struct
from array import array
I4,I8,IA4,IA8,RGB565,RGB5A3,RGBA8,CMPR=0,1,2,3,4,5,6,14
P_RGBA8,P_RGBA5551,P_RGB565,P_RGBA4,P_LA8,P_L8,P_LA4,P_L4=0,2,3,4,5,7,9,10             # native::PixelFormat
BITS={P_RGBA8:32,P_RGBA5551:16,P_RGB565:16,P_RGBA4:16,P_LA8:16,P_L8:8,P_LA4:8,P_L4:4}
GRIS=(I4,I8)                                                                          # su alfa es el propio gris: basta guardar el gris
# ---- Lo que hay en el disco: filas desde arriba, cada punto (rojo, verde, azul, alfa)
x5=[v<<3|v>>2 for v in range(32)]; x6=[v<<2|v>>4 for v in range(64)]; x3=[v<<5|v<<2|v>>1 for v in range(8)]
def c565(v): return x5[v>>11],x6[v>>5&63],x5[v&31],255
def c5a3(v): return (x5[v>>10&31],x5[v>>5&31],x5[v&31],255) if v&0x8000 else ((v>>8&15)*17,(v>>4&15)*17,(v&15)*17,x3[v>>12&7])
def lee(f,an,al,d):
    a,h=an+3&~3,al+3&~3; T={I4:(8,8),CMPR:(8,8),I8:(8,4),IA4:(8,4)}.get(f,(4,4)); a,h=-(-an//T[0])*T[0],-(-al//T[1])*T[1]; s=[None]*(a*h); p=0
    for by in range(0,h,T[1]):
        for bx in range(0,a,T[0]):
            if f==CMPR:
                for q in range(4):
                    c0,c1,bits=struct.unpack_from('>HHI',d,p); p+=8; A,B=c565(c0),c565(c1); ox,oy=bx+4*(q&1),by+4*(q>>1)
                    if c0>c1: c=[A,B,tuple((B[k]*3+A[k]*5)>>3 for k in range(3))+(255,),tuple((A[k]*3+B[k]*5)>>3 for k in range(3))+(255,)]
                    else: m=tuple((A[k]+B[k])//2 for k in range(3)); c=[A,B,m+(255,),m+(0,)]
                    for i in range(16): s[(oy+(i>>2))*a+ox+(i&3)]=c[bits>>(30-2*i)&3]
                continue
            for y in range(by,by+T[1]):
                for x in range(bx,bx+T[0]):
                    if f==I4: v=(d[p>>1]>>(4 if not p&1 else 0)&15)*17; p+=1; c=(v,v,v,v)
                    elif f==I8: v=d[p]; p+=1; c=(v,v,v,v)
                    elif f==IA4: v=(d[p]&15)*17; c=(v,v,v,(d[p]>>4)*17); p+=1
                    elif f==IA8: v=d[p+1]; c=(v,v,v,d[p]); p+=2
                    elif f==RGB565: c=c565(d[p]<<8|d[p+1]); p+=2
                    elif f==RGB5A3: c=c5a3(d[p]<<8|d[p+1]); p+=2
                    elif f==RGBA8: i=(y&3)*8+(x&3)*2; c=(d[p+i+1],d[p+32+i],d[p+33+i],d[p+i])
                    else: raise ValueError(f'imagen de formato {f}')
                    s[y*a+x]=c
            if f==I4: p=p+1&~1
            if f==RGBA8: p+=64
    return [s[y*a+x] for y in range(al) for x in range(an)]
# ---- Niveles menores: cada punto, la media de cuatro; el color cuenta según su alfa, para que lo que no se ve no asome por los bordes
def mitad(P,a,h,gris):
    r=[]
    for y in range(0,h,2):
        for x in range(0,a,2):
            q=(P[y*a+x],P[y*a+x+1],P[(y+1)*a+x],P[(y+1)*a+x+1]); s=q[0][3]+q[1][3]+q[2][3]+q[3][3]
            if gris or not s: v=[(q[0][k]+q[1][k]+q[2][k]+q[3][k]+2)>>2 for k in(0,1,2)]
            else: v=[(q[0][k]*q[0][3]+q[1][k]*q[1][3]+q[2][k]*q[2][3]+q[3][k]*q[3][3]+(s>>1))//s for k in(0,1,2)]
            r.append((v[0],v[1],v[2],s+2>>2))
    return r
# ---- Al PICA: baldosas de 8 x 8 desde la fila de abajo, con los bits de fila y columna entrelazados
@functools.lru_cache(None)
def orden(a,h):
    b=[((i&1)|(i>>1&2)|(i>>2&4),(i>>1&1)|(i>>2&2)|(i>>3&4)) for i in range(64)]
    return [(h-1-ty-y)*a+tx+x for ty in range(0,h,8) for tx in range(0,a,8) for x,y in b]
def n(v,bits): t=(1<<bits)-1; return (v*t+127)//255
def escribe(P,a,h,f):
    Q=[P[i] for i in orden(a,h)]
    if f==P_L8: return bytes(c[0] for c in Q)
    if f==P_LA8: return b''.join(bytes((c[3],c[0])) for c in Q)
    if f==P_LA4: return bytes(n(c[0],4)<<4|n(c[3],4) for c in Q)
    if f==P_L4: return bytes(n(Q[i][0],4)|n(Q[i+1][0],4)<<4 for i in range(0,len(Q),2))
    if f==P_RGBA8: return b''.join(bytes((c[3],c[2],c[1],c[0])) for c in Q)
    g={P_RGB565:lambda c:n(c[0],5)<<11|n(c[1],6)<<5|n(c[2],5),P_RGBA5551:lambda c:n(c[0],5)<<11|n(c[1],5)<<6|n(c[2],5)<<1|(c[3]>127),P_RGBA4:lambda c:n(c[0],4)<<12|n(c[1],4)<<8|n(c[2],4)<<4|n(c[3],4)}[f]
    return array('H',map(g,Q)).tobytes()
def formato(f,P):
    if f==I8: return P_L8
    if f==I4: return P_L4
    if f==IA8: return P_LA8
    if f==IA4: return P_LA4
    al={c[3] for c in P}
    if al=={255}: return P_RGB565
    if al<={0,255}: return P_RGBA5551
    return P_RGBA8 if f==RGBA8 else P_RGBA4
@functools.lru_cache(None)
def imagen(cab,d):
    """(cabecera native::Image sin sitio, píxeles) de una cabecera ResTIMG y sus datos, en el orden de la Wii"""
    f=cab[0]; an,al=struct.unpack_from('>HH',cab,2); ws,wt,mi,ma=cab[6],cab[7],cab[0x14],cab[0x15]; sesgo=struct.unpack_from('>h',cab,0x1A)[0]
    P=lee(f,an,al,d); lado=lambda v:max(8,1<<(v-1).bit_length()); A,H=lado(an),lado(al)
    if (A,H)!=(an,al):                                         # el resto repite el borde, o la imagen entera si se repite y no llega a 8
        def en(v,t,w): return min(v,t-1) if w==0 or t&(t-1) else v%t if w==1 or not v//t&1 else t-1-v%t
        P=[P[en(y,al,wt)*an+en(x,an,ws)] for y in range(H) for x in range(A)]
    fo=formato(f,P); gris=all(c[0]==c[3] for c in P) or f in GRIS; niveles=[]; a,h=A,H
    while True:
        niveles.append(escribe(P,a,h,fo))
        if a<16 or h<16 or mi==0 or max(an,al)>255: break      # sin filtro, los puntos se quieren ver; las grandes llenan la pantalla, estiradas
        P=mitad(P,a,h,gris); a//=2; h//=2
    px=b''.join(niveles); alfa=0 if fo==P_RGB565 else 1 if fo==P_RGBA5551 else 2; k=len(niveles)
    return struct.pack('<BBHHBBBBBBIIBBBBBBh',fo,alfa,an,al,ws if not an&(an-1) else 0,wt if not al&(al-1) else 0,A.bit_length()-1,H.bit_length()-1,0,0,len(px),0,mi&1 if k==1 else 5,ma&1,0,(k-1)*8,k,0,0),px
def agranda(P,a,h,z,ws,wt):
    """la imagen z veces mayor: lo que el filtro vería entre punto y punto"""
    if z==1: return P
    def en(v,t,w): return v%t if w==1 else min(max(v,0),t-1) if w==0 else min(v%(2*t),2*t-1-v%(2*t))
    def lados(t,w): return [(en((2*i+1-z)//(2*z),t,w),en((2*i+1-z)//(2*z)+1,t,w),(2*i+1-z)%(2*z)) for i in range(t*z)]
    r=[]
    for y0,y1,v in lados(h,wt):
        for x0,x1,u in lados(a,ws):
            q=(P[y0*a+x0],P[y0*a+x1],P[y1*a+x0],P[y1*a+x1]); p=((2*z-u)*(2*z-v),u*(2*z-v),(2*z-u)*v,u*v)
            r.append(tuple((sum(c[k]*g for c,g in zip(q,p))+2*z*z)//(4*z*z) for k in range(4)))
    return r
def con_niveles(cab,d):
    """como imagen(), con los niveles que trae el disco (las cuerdas: de lejos, lisas y más claras). La PICA no los tiene de menos
    de 8 puntos: se agranda la imagen hasta que quepan, y el sesgo deja cada nivel a la distancia de siempre"""
    f,k=cab[0],cab[0x18]; an,al=struct.unpack_from('>HH',cab,2); z=max(1,8//(min(an,al)>>k-1)); N=[]; o=0
    for i in range(k): a,h=an>>i,al>>i; N.append((agranda(lee(f,a,h,d[o:]),a,h,z,cab[6],cab[7]),a*z,h*z)); o+=tam(f,a,h)
    fo=formato(f,[c for P,_,_ in N for c in P]); px=b''.join(escribe(P,a,h,fo) for P,a,h in N); alfa=0 if fo==P_RGB565 else 1 if fo==P_RGBA5551 else 2
    return struct.pack('<BBHHBBBBBBIIBBBBBBh',fo,alfa,an,al,cab[6],cab[7],(an*z).bit_length()-1,(al*z).bit_length()-1,ENTERA|MEZCLA,0,len(px),0,5,cab[0x15]&1,0,(k-1)*8,k,0,struct.unpack_from('>h',cab,0x1A)[0]-100*(z.bit_length()-1)),px
ENTERA,MEZCLA=6,32                                                                     # native::ImageWholeS|ImageWholeT, ImageBlended
MARCA=0x474D494E                                                                       # port::imagen::kMarca: ya es una native::Image
def tam(f,an,al):
    """bytes del primer nivel en el disco"""
    b,h,t={I4:(8,8,32),CMPR:(8,8,32),I8:(8,4,32),IA4:(8,4,32),RGBA8:(4,4,64)}.get(f,(4,4,32)); return -(-an//b)*-(-al//h)*t
def bti(v,p=0):
    """una imagen suelta, sola o dentro de otro archivo: la native::Image queda donde estaba su cabecera y los píxeles van al final"""
    cab=bytes(v.o[p:p+0x20]); f=cab[0]; an,al=struct.unpack_from('>HH',cab,2); o=p+(struct.unpack_from('>I',cab,0x1C)[0] or 0x20)
    if (an,al)==(64,4): import otros; return otros.numeros_timg(v,p)      # los degradados de los mapas de luz: los lee el procesador
    if struct.unpack_from('>H',cab,10)[0]: raise ValueError('imagen suelta con paleta')
    c,px=con_niveles(cab,bytes(v.o[o:])) if cab[0x18]>1 else imagen(cab,bytes(v.o[o:o+tam(f,an,al)]))
    if not p: v.b=bytearray(0x20)
    v.b+=bytes(-len(v.b)%128); v.b[p:p+0x20]=c[:16]+struct.pack('<I',MARCA)+c[20:]+struct.pack('<i',len(v.b)-p); v.b+=px
    if v.b[:4]==b'bres': struct.pack_into('<I',v.b,8,len(v.b))
    if not p: v.o=bytes(v.b); v.m=bytearray(b'\1'*len(v.b))
def jpc(v):
    """v (vuelta.Vuelta) sale con otro tamaño"""
    import otros
    otros.numeros_jpc(v); p=v.W(12); m=bytearray(v.b[:p]); q=[]
    for _ in range(v.H(10)):
        z=v.W(p+4); cab=v.o[p+0x20:p+0x40]; o=p+0x20+(struct.unpack_from('>I',cab,0x1C)[0] or 0x20)
        if v.o[p:p+4]!=b'TEX1' or struct.unpack_from('>H',cab,10)[0]: raise ValueError('partículas: imagen con paleta')
        q.append((bytes(v.b[p:p+0x20]),*imagen(cab,v.o[o:p+z]))); p+=z
    b=len(m)+0x40*len(q); sitio=b+127&~127; px=b''
    for nombre,cab,d in q:
        r=len(m)+0x20; m+=nombre[:4]+struct.pack('<I',0x40)+nombre[8:]+cab+struct.pack('<i',sitio+len(px)-r); px+=d+bytes(-len(d)%128)
    m+=bytes(sitio-len(m))+px+bytes(96); v.b=m; v.o=bytes(m); v.m=bytearray(b'\1'*len(m))

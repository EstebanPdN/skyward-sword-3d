"""Los demás formatos del disco (todo lo que no es BRRES) al orden de bytes de la 3DS. Igual que en brres.py: nada
cambia de sitio, cada número se gira una vez y lo que son bytes sueltos se queda como está."""
import struct
from vuelta import Vuelta
# ---- colisiones
def dzb(v):
    v.w(0,13); g=lambda i:(v.W(8*i),v.W(8*i+4)); (nv,ov),(nt,ot),(nb,ob),(na,oa),(ng,og),(ni,oi)=[g(i) for i in range(6)]
    v.w(ov,3*nv); v.h(ot,5*nt); v.h(ob,nb); v.h(oa,10*na); v.w(oi,4*ni)
    for i in range(ng): p=og+0x34*i; v.w(p,4); v.h(p+16,3); v.w(p+0x18,3); v.h(p+0x24,6); v.w(p+0x30)
def kcl(v):
    P,N,T,B=(v.W(4*i) for i in range(4)); v.w(0,min(P,0x3C)//4); v.w(P,(N-P)//12*3); v.w(N,(T+16-N)//4)
    for p in range(T+16,B-15,16): v.w(p); v.h(p+4,6)
    bx,sy,sz=v.W(0x2C),v.W(0x30),v.W(0x34); m=[~v.W(0x20+4*i)&0xFFFFFFFF for i in range(3)]
    raiz=((m[0]>>bx)+1)*((m[1]>>bx)+1)*((m[2]>>bx)+1); pila=[(B,raiz)]; tot=len(v.b)
    while pila:
        b,n=pila.pop()
        if not v.una(b): continue
        v.w(b,n)
        for i in range(n):
            e=v.W(b+4*i); q=b+(e&0x7FFFFFFF)
            if e>>31:
                k=q+2
                if v.una(-k): 
                    while k+2<=tot:
                        if v.toca(k): break             # una lista puede empezar dentro de otra
                        v.h(k)
                        if not v.H(k): break
                        k+=2
            else: pila.append((q,8))
def plc(v): v.w(0); v.h(4,2); v.w(8,5*v.H(6))
# ---- escenarios y sucesos
BZS={b'AREA':(0x20,'wwwwwwhhbbbb'),b'BPNT':(0x28,'w'*9),b'SBPT':(0x28,'w'*9),b'CAM ':(0x2C,'hhwwwwhhhh'),b'EVNT':(0x38,'hhhbbbbbbbbbbbbhhh'),
 b'LYLT':(4,''),b'LYSE':(4,'h'),b'OBJ ':(0x24,'wwwwwhhhh'),b'OBJS':(0x24,'wwwwwhhhh'),b'DOOR':(0x24,'wwwwwhhhh'),b'STAG':(0x30,'w'*8+'hhhh'),
 b'SOBJ':(0x30,'w'*8+'hhhh'),b'SOBS':(0x30,'w'*8+'hhhh'),b'SNDT':(0x30,'w'*8+'hhhh'),b'STAS':(0x30,'w'*8+'hhhh'),b'TBOX':(0x24,'wwwwwhhhh'),b'SCEN':(0x28,''),b'PATH':(12,'bbhhh'),b'SPTH':(12,'bbhhh'),
 b'PNT ':(16,'www'),b'SPNT':(16,'www'),b'PCAM':(0x24,'w'*8),b'PLY ':(0x18,'wwwwhhhh'),b'STIF':(0x14,'wwwh')}
def campos(v,p,f):
    for c in f:
        if c=='w': v.w(p); p+=4
        elif c=='h': v.h(p); p+=2
        else: p+=1
def bzs(v):
    def seccion(p):
        t=v.o[p:p+4]; n=v.H(p+4); v.w(p); v.h(p+4); v.w(p+8); q=p+v.W(p+8)
        if not n: return
        if t in(b'V001',b'LAY '):
            for i in range(n):
                if t==b'V001': seccion(q+12*i)
                else:                                  # capa: {cuántas, sitio de sus secciones}
                    e=q+8*i; v.h(e); v.w(e+4)
                    for j in range(v.H(e)): seccion(e+v.W(e+4)+12*j)
        elif t in(b'ARCN',b'OBJN'): v.h(q,n)
        elif t==b'RMPL':
            for i in range(n):
                e=q+4*i; v.h(e+2); k=e+v.H(e+2)
                for k in range(k,k+2*v.o[e+1],2):       # dos salas pueden apuntar a la misma lista, la primera con cero vecinas
                    if v.una(k): v.h(k)
        elif t==b'FILE': v.h(q,n)
        elif t in BZS:
            z,f=BZS[t]
            for i in range(n): campos(v,q+z*i,f)
        else: raise ValueError(f'sección {t}')
    seccion(0)
def zev(v):
    if v.o[:2]!=b'wZ': raise ValueError('zev')
    if v.o[:4]==b'wZ2c':                               # parámetros de cámara
        v.w(0); v.h(4,4); a,b,c,d=(v.H(4+2*i) for i in range(4)); p=12; v.w(p,a); p+=4*a; v.h(p,b); p+=2*b
        for i in range(c): v.w(p); v.h(p+4,3); p+=10
        for i in range(d): v.h(p+16,10); p+=0x24
        return
    v.h(2,5); v.h(14,3); s,a,c,cd,d,ni,nf,ns=[v.H(2+2*i) for i in range(5)]+[v.H(14+2*i) for i in range(3)]; p=0x14
    for i in range(s+a): v.h(p+0x20); v.h(p+0x24,2); p+=0x28
    for i in range(c): v.h(p+0x10,3); v.h(p+0x18,2); p+=0x1C
    for i in range(cd): v.w(p); v.h(p+4,4); p+=12
    for i in range(d): v.w(p); v.h(p+6,3); p+=12
    v.w(p,ni+nf)
def navi(v):
    v.w(0); v.h(4,4); v.w(12,4); n=[v.H(4+2*i) for i in range(4)]; o=[v.W(12+4*i) for i in range(4)]
    v.h(o[0],2*n[0]); v.h(o[2],2*n[2])
    for i in range(n[1]): v.w(o[1]+8*i); v.h(o[1]+8*i+4,2)
    for i in range(n[3]): p=o[3]+24*i; v.w(p); v.h(p+4,2); v.h(p+12,6)
def variable(v,p):                                     # número variable de JSystem: 16 o 32 bits
    a=v.H(p)
    if a&0x8000: t=(a&0x7FFF)<<16|v.H(p+2); v.h(p,2); v.w(p+4); return t,v.W(p+4),p+8
    v.h(p,2); return a,v.H(p+2),p+4
def sube(n): return n+3&~3
def fvb(v,p):
    v.h(p+4,2); v.w(p+8,2); n=v.W(p+12); p+=16
    for _ in range(n):
        z=v.W(p); t=v.H(p+4); v.w(p); v.h(p+4,2); q=p+8+sube(v.H(p+6)); fin=p+z
        while q<fin:
            tam,cl,c=variable(v,q); q=c+sube(tam)
            if cl==0: break
            if cl==0x10:
                v.w(c); k=c+4
                for _ in range(v.W(c)): v.w(k); k+=4+sube(v.W(k))
            elif cl==0x15: v.h(c,2)
            else: v.w(c,tam//4)
        p=fin
def ctb(v,p):                                          # sitios de referencia de la escena: {tamaño, clase, letras del nombre}, nombre, x y z giro
    v.w(p); v.h(p+4,2); v.w(p+8,2); n=v.W(p+12); p+=16
    for _ in range(n):
        fin=p+v.W(p); v.w(p); v.h(p+4,2); q=p+8+sube(v.H(p+6)); v.w(q,(fin-q)//4); p=fin
def datos_demo(v,p,fin):                               # {estado, [cuántos], valores} seguidos
    while p<fin and v.o[p]:
        e=v.o[p]; p+=1; n=1
        if e&8: n=v.o[p]; p+=1
        if e&7==0:                                     # textos acabados en cero
            for _ in range(n): p=v.o.index(0,p)+1
            continue
        z=(0,1,2,4,8,16,32,64)[e&7]
        if z==2: v.h(p,n)
        elif z>=4: v.w(p,n*z//4)
        p+=z*n
def stb(v):
    v.w(0); v.h(4,2); v.w(8,2); v.h(0x18,4); n=v.W(12); p=0x20
    for _ in range(n):
        z=v.W(p); t=v.o[p+4:p+8]; v.w(p,2); fin=p+z
        if t in(b'JFVB',b'JCTB'): (fvb if t==b'JFVB' else ctb)(v,p+8); p=fin; continue
        v.h(p+8,2); q=p+12+sube(v.H(p+10))              # también el de control (tipo -1): lleva su nombre, «$ctl»
        while q<fin:
            c=v.W(q); v.w(q); q+=4; k=c>>24
            if k<0x80: continue
            f=q+(c&0xFFFFFF)
            while q<f:
                tam,cl,b=variable(v,q); q=b+sube(tam)
                if not tam: continue
                if cl<4: v.w(b,tam//4)
                elif cl==0x80: datos_demo(v,b,b+tam)
                elif cl==0x81:
                    v.h(b,2); m=v.H(b+2)
                    if m==4 and not v.o[b+4]: v.w(b+4)
                    datos_demo(v,b+4+sube(m),b+tam)
                elif cl==0x82: pass
                elif cl<0x100: raise ValueError(f'párrafo {cl:#x}')
                elif cl&0x1F not in(0x10,0x18): v.w(b,tam//4)
            q=f
        p=fin
# ---- textos
def msb(v):
    v.h(8); v.h(0xE); v.w(0x12); n=v.H(0xE); p=0x20
    for _ in range(n):
        t=v.o[p:p+4]; z=v.W(p+4); v.w(p+4); v.h(p+8); d=p+16
        if t in(b'LBL1',b'FEN1',b'ALI1',b'TGG2',b'SLB1',b'CLB1',b'ALB1'):
            c=v.W(d); v.w(d,1+2*c); q=d+4+8*c
            for i in range(sum(v.W(d+4+8*i) for i in range(c))): q+=1+v.o[q]; v.w(q); q+=4
        elif t=='TXT2'.encode():
            c=v.W(d); v.w(d,1+c); i=d+4+4*c; v.h(i,(d+z-i)//2)
        elif t==b'ATR1': v.w(d,2)
        elif t==b'TSY1': v.w(d,z//4)
        elif t==b'FLW3':
            c=v.H(d); v.h(d,2); r=d+16
            for i in range(c): v.w(r+4); v.h(r+8,4); r+=16
            v.h(r,(d+z-r)//2)
        elif t==b'REF1': v.w(d,z//4)
        elif t==b'CLR1': v.w(d)
        else: raise ValueError(f'bloque {t}')
        p=d+z+15&~15
# ---- pantallas
def bloques(v):
    v.w(0) if v.o[:3] in(b'RFN',) else None; v.h(4,2); v.w(8); v.h(12,2); p=v.H(12)
    for _ in range(v.H(14)): z=v.W(p+4); yield v.o[p:p+4],p,z; p+=z
def rlyt(v):
    v.w(0)                                             # la firma se compara como número
    for t,p,z in bloques(v):
        v.w(p,2); q=p+8
        if t==b'lyt1': v.w(p+12,2)
        elif t in(b'txl1',b'fnl1'):
            n=v.H(q); v.h(q)
            for i in range(n): v.w(q+4+8*i)
        elif t==b'mat1':
            n=v.H(q); v.h(q); v.w(q+4,n)
            for i in range(n):
                m=p+v.W(q+4+4*i)
                if not v.una(m): continue
                v.h(m+0x14,12); v.w(m+0x3C); f=v.W(m+0x3C); k=m+0x40
                for _ in range(f&15): v.h(k); k+=4
                v.w(k,5*(f>>4&15)); k+=20*(f>>4&15); k+=4*(f>>8&15); k+=4*(f>>25&1); k+=4*(f>>27&1); k+=4*(f>>12&1); v.w(k,5*(f>>13&3))
        elif t in(b'pan1',b'bnd1',b'pic1',b'txt1',b'wnd1'):
            v.w(p+0x24,10)
            if t==b'pic1': v.w(p+0x4C,4); v.h(p+0x5C); v.w(p+0x60,8*v.o[p+0x5E])
            if t==b'txt1':
                v.h(p+0x4C,4); v.w(p+0x58,7); o=v.W(p+0x58)
                if o: v.h(p+o,v.H(p+0x4E)//2)
            if t==b'wnd1':
                v.w(p+0x4C,4); v.w(p+0x60,2); c=p+v.W(p+0x60); v.w(c,4); v.h(c+16); v.w(c+20,8*v.o[c+18]); r=p+v.W(p+0x64); n=v.o[p+0x5C]; v.w(r,n)
                for i in range(n): v.h(p+v.W(r+4*i))
        elif t in(b'grp1',): v.h(p+0x18)
        elif t==b'usd1':
            n=v.H(q); v.h(q)
            for i in range(n):
                e=q+4+12*i; v.w(e,2); v.h(e+8); d=e+v.W(e+4)
                if v.o[e+10] in(1,2): v.w(d,v.H(e+8))
def rlan(v):
    v.w(0)
    for t,p,z in bloques(v):
        v.w(p,2)
        if t==b'pat1':
            v.h(p+8,2); v.w(p+12,2); v.h(p+20,2)
        elif t==b'pah1': v.w(p+8); v.h(p+12)
        elif t==b'pai1':
            v.h(p+8); v.h(p+12,2); v.w(p+16); nf,nc=v.H(p+12),v.H(p+14); v.w(p+20,nf); T=p+v.W(p+16); v.w(T,nc)
            for i in range(nc):
                c=p+v.W(T+4*i); n=v.o[c+20]; v.w(c+24,n)
                for j in range(n):
                    a=c+v.W(c+24+4*j); m=v.o[a+4]; v.w(a); v.w(a+8,m)
                    for k in range(m):
                        g=a+v.W(a+8+4*k); v.h(g+4); v.w(g+8); K=g+v.W(g+8); N=v.H(g+4)
                        if not v.una(K): continue
                        if v.o[g+2]==2: v.w(K,3*N)
                        else:
                            for x in range(N): v.w(K+8*x); v.h(K+8*x+4)
def rfnt(v):
    for t,p,z in bloques(v):
        v.w(p,2); d=p+8
        if t==b'FINF': v.h(d+2); v.w(d+8,3)
        elif t==b'TGLP': v.w(d+4); v.h(d+8,6); v.w(d+20)
        elif t==b'CWDH': v.h(d,2); v.w(d+4)
        elif t==b'CMAP':
            v.h(d,4); v.w(d+8); m=v.H(d+4); a,b=v.H(d),v.H(d+2)
            v.h(d+12,1 if m==0 else b-a+1 if m==1 else 1+2*v.H(d+12))
# ---- imágenes sueltas
def timg(v,o): import particulas; particulas.bti(v,o)  # la imagen queda como la lee la PICA, los píxeles al final
def numeros_timg(v,o):
    v.h(o+2,2); v.h(o+10); v.w(o+12); v.h(o+0x1A); v.w(o+0x1C); n=v.H(o+10); p=v.W(o+12)
    if n and p and v.una(o+p): v.h(o+p,n)
def bti(v): timg(v,0)
def tpl(v):
    v.w(0,3); n=v.W(4); o=v.W(8); v.w(o,2*n)
    for i in range(n):
        a,b=v.W(o+8*i),v.W(o+8*i+4)
        if a and v.una(a): v.h(a,2); v.w(a+4,7)
        if b and v.una(b): v.h(b); v.w(b+4,2); v.h(v.W(b+8),v.H(b))
# ---- partículas
def jpc(v): import particulas; particulas.jpc(v)
def numeros_jpc(v):                                    # las imágenes, en particulas.py
    v.w(0,2); v.h(8,2); v.w(12); p=16
    for _ in range(v.H(8)):
        nb=v.H(p+2); nt=v.o[p+6]; v.h(p,2); p+=8
        for _ in range(nb):
            t=v.o[p:p+4]; z=v.W(p+4); v.w(p,2)
            if t==b'FLD1': v.w(p+8,14)
            elif t==b'KFA1': v.w(p+12,4*v.o[p+9])
            elif t==b'BEM1': v.w(p+8,24); v.h(p+0x68,8)
            elif t==b'BSP1':
                f=v.W(p+8); v.w(p+8); v.h(p+12,2); v.w(p+16,2); v.h(p+0x18); v.h(p+0x24); q=p+0x34
                if f&0x4000000: v.w(q,10)
                cf=v.o[p+0x21]
                for b,k,n in((2,12,0x22),(8,14,0x23)):
                    if cf&b:
                        q=p+v.H(p+k)
                        if v.una(q):
                            for i in range(v.o[p+n]): v.h(q+6*i)
            elif t==b'ESP1': v.w(p+8,8); v.h(p+0x28,2); v.w(p+0x2C,13)
            elif t==b'SSP1': v.w(p+8,11); v.w(p+0x3C); v.h(p+0x40,2); v.h(p+0x46)
            elif t==b'ETX1': v.w(p+8,17)
            elif t==b'TDB1': v.h(p+8,nt)
            else: raise ValueError(f'partículas: {t}')
            p+=z
    p=v.W(12)
    for _ in range(v.H(10)): z=v.W(p+4); v.w(p,2); numeros_timg(v,p+0x20); p+=z
def jpn(v): v.h(0,len(v.b)//2)
# ---- luz, niebla y paletas
def egg(v,p=0):
    t=v.o[p:p+4]; z=v.W(p+4); ver=v.o[p+8]; v.w(p+4); v.h(p+9); v.w(p+12); d=p+16
    if t==b'FOGD': v.w(d,4); v.h(d+0x16); v.w(d+0x18,2)
    elif t==b'FOGM':
        v.h(d)
        for i in range(v.H(d)): egg(v,d+4+0x30*i)
    elif t==b'LOBJ': v.h(d+4,2); v.w(d+8,7); v.w(d+0x2C,4); v.h(d+0x3C,2)
    elif t==b'LGHT':
        v.h(d,2); q=d+{0:0x20,1:0x38}.get(ver,0x18)
        for i in range(v.H(d)): egg(v,q); q+=v.W(q+4)
    elif t==b'LMAP':
        v.h(d); q=d+16
        for i in range(v.H(d)): egg(v,q); q+=v.W(q+4)
    elif t==b'LTEX':
        v.h(d); v.h(d+0x25) if ver>=3 else None; v.w(d+0x28,1 if ver==0 else 2); q=d+(0x2C if ver==0 else 0x38 if ver<3 else 0x78)
        if ver>=3: v.w(d+0x54)
        for i in range(v.H(d)): v.w(q+8*i)
    elif t==b'PDOF': v.h(d); v.w(d+8,10)
    elif t==b'PBLM':
        v.w(d); v.h(d+12,2); [v.w(d+k,2) for k in(0x10,0x30,0x50)]; v.w(d+0x8C,2) if z>=0xA4 else None
    elif t==b'BDFP': v.w(d,4); v.w(d+0x14,2); v.w(d+0x24,2)
    elif t==b'BEDG': v.w(d+4,6)
    else: raise ValueError(f'EGG {t}')
def spf1(v,p):
    v.w(p+0x18); v.w(p+0x20,2); s=p+0x30; v.w(s); v.w(s+12,2)
    for k in(0x34,0x80,0xCC,0x118): v.w(s+k,11 if k<0x118 else 10)
    v.w(p+0x170+0x1C,6); v.w(p+0x1A8,5); q=p+0x1BC; v.w(q+4,2); v.w(q+16,2); q=p+0x1DC; v.w(q,4); v.h(q+0x12); v.w(q+0x14,4)
def spf(v):
    v.w(0)
    for p in range(4,len(v.b)-0x207,0x208): spf1(v,p)
def sff(v):
    v.w(0)
    for p in range(4,len(v.b)-11,12): v.w(p+4,2)
def nada(v): pass
def endat(v): v.w(0); v.h(4); v.h(8); v.w(12,3)
def head(v):
    v.h(4,3); v.w(12,4); a,b,c,d=(v.W(12+4*i) for i in range(4)); v.w(a,3*v.H(4)); v.w(b,3*v.H(6)); v.h(c,v.H(8)); v.h(d,v.H(8))
def bil(v):
    v.w(4,3)
    for i in range(v.W(8)): v.w(16+0x1C*i+12,4)
def gradacion(v):
    v.w(4)
    for i in range(v.W(4)): v.w(8+0x2C*i+0x20,2)
def mapa(v):
    for p in range(0,len(v.b)-0x1B,0x1C): v.w(p,3); v.h(p+12,3)
def csv(v): v.h(0,len(v.b)//2)
def dat(v):
    m=v.o[:4]
    if m[:2]==b'wZ': zev(v)
    elif m==b'V001': navi(v)
    elif m==b'CSVD': gradacion(v)
    elif m==b'\0\0\0\6': mapa(v)
    else: raise ValueError(f'dat {m}')
def u8(v):                                             # archivo U8: cabecera e índice (lo de dentro, en convierte.py)
    v.w(0,4); n=v.W(v.W(4)+8); v.w(v.W(4),3*n)
F={'.dzb':dzb,'.kcl':kcl,'.plc':plc,'.bzs':bzs,'.dat':dat,'.stb':stb,'.msbt':msb,'.msbf':msb,'.msbp':msb,'.brlyt':rlyt,'.brlan':rlan,'.brfnt':rfnt,
 '.bti':bti,'.tpl':tpl,'.jpc':jpc,'.jpn':jpn,'.spf':spf,'.pal':spf,'.sff':sff,'.eaf':nada,'.mcf':nada,'.endat':endat,'.entxt':nada,'.bin':head,'.bil':bil,'.csv':csv,
 '.blmap':egg,'.blight':egg,'.bfog':egg,'.bfobj':egg,'.bdfp':egg,'.bblm':egg,'.bdof':egg,'.bedge':egg}

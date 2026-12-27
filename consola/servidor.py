#!/usr/bin/env python3
"""servidor.py archivo: da a la consola (cargador/main.cpp) los bloques de data.skyward que le faltan, y recibe archivos
sueltos (capturas, registros) en build/consola/recibido."""
import os,pathlib,socket,struct,sys,threading,time,zlib
from concurrent.futures import ThreadPoolExecutor
A=pathlib.Path(sys.argv[1]); B=1<<20; PUERTO=17990; R=pathlib.Path(__file__).resolve().parent.parent/'build/consola/recibido'
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent.parent/'juego')); import empaqueta
def lista():                                            # y el trozo por el que se empieza: el sonido (1,4 GB) va al final
    n=A.stat().st_size; k=(n+B-1)//B; antes=min((s for x,(s,_) in empaqueta.indice(A).items() if not x.startswith(b'sound/')),default=0)//B
    def suma(i):
        with open(A,'rb') as f: f.seek(i*B); b=f.read(B)
        return struct.pack('<2I',zlib.crc32(b),zlib.adler32(b))
    with ThreadPoolExecutor(8) as x: s=b''.join(x.map(suma,range(k)))
    return struct.pack('<2IQ2I',0x4C445753,B,n,k,antes)+s
def todo(c,n):
    b=b''
    while len(b)<n:
        x=c.recv(n-len(b))
        if not x: raise EOFError
        b+=x
    return b
def atiende(c,quien):
    c.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
    try:
        with c,open(A,'rb') as f:
            while True:
                op,n=struct.unpack('<2I',todo(c,8))
                if op==0: return
                if op==1: c.sendall(alDia()); print(time.strftime('%H:%M:%S'),quien[0],'pide la lista',flush=True)
                elif op==2: f.seek(n*B); c.sendall(f.read(B))
                elif op==5: f.seek(n<<17); c.sendall(f.read(1<<17))
                elif op==3:                             # archivo: n = largo del nombre; detrás, el tamaño
                    nombre=os.path.basename(todo(c,n).decode()); t,=struct.unpack('<I',todo(c,4)); R.mkdir(parents=True,exist_ok=True); (R/nombre).write_bytes(todo(c,t)); print(time.strftime('%H:%M:%S'),nombre,t,flush=True)
                elif op==4: print(time.strftime('%H:%M:%S'),todo(c,n).decode(errors='replace'),flush=True)
    except (EOFError,OSError) as e: print('corte',quien,e,flush=True)
LISTA=lista(); FECHA=A.stat().st_mtime; turno=threading.Lock()
def alDia():
    global LISTA,FECHA
    with turno:
        if A.stat().st_mtime!=FECHA: FECHA=A.stat().st_mtime; LISTA=lista()
        return LISTA
s=socket.create_server(('0.0.0.0',PUERTO),backlog=16); print('listo:',A,len(LISTA)//8,'bloques',flush=True)
while True: threading.Thread(target=atiende,args=s.accept(),daemon=True).start()

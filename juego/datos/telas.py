#!/usr/bin/env python3
"""telas.py disco salida.bin: la vela (d_a_obj_sail) y la bandera del barco del pasado (d_a_obj_flag) empiezan con una forma que el juego lleva
escrita en el código de sus módulos. Aquí se lee de rels.arc, del disco del usuario: 840 números (216 y 624), en el orden de la 3DS (lo lee swTelas)."""
import pathlib,struct,sys
import comun
# El código de cada módulo copia sus números de .rodata, donde los repetidos están una sola vez: (primer número, sitio en .rodata, cuántos)
VELA=[(0,0x94,24),(24,0x44,1),(25,0x98,2),(27,0xF4,162)]+[(189+3*i,x,1) for i,x in enumerate((0x94,0x37C,0x50,0x380,0x18,0x78,0x384,0x388,0x44))]+[(191+3*i,0x9C,1) for i in range(9)]
BANDERA=[(0,0x718,1),(1,0x7C4,272),(273,0x718,1),(274,0xC04,38),(315,0xC9C,270),(588,0x10D4,36)]
def tabla(rel,tramos,cuantos):
    n,t=struct.unpack_from('>2I',rel,0xC); assert n>4; de=struct.unpack_from('>I',rel,t+8*4)[0]&~3; r=[0.0]*cuantos # .rodata es la sección 4
    for a,s,k in tramos: r[a:a+k]=struct.unpack_from(f'>{k}f',rel,de+s)
    return r
def telas(b):
    r=[]; F={n.rsplit('/',1)[-1]:(o,s) for n,o,s in comun.u8(b)}
    for m,t,k in(('d_a_obj_sailNP.rel',VELA,216),('d_a_obj_flagNP.rel',BANDERA,624)):
        q=[x for x in F if x.startswith(m)]; assert len(q)==1,m
        o,s=F[q[0]]; d=bytes(b[o:o+s]); r+=tabla(comun.abre(d) if comun.comprimido(d) else d,t,k)
    assert all(abs(x)<1e5 for x in r); return struct.pack(f'<{len(r)}f',*r)
if __name__=='__main__': pathlib.Path(sys.argv[2]).write_bytes(telas((pathlib.Path(sys.argv[1])/'rels.arc').read_bytes()))

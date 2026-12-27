"""LZ y archivos U8 del disco del usuario, para el Mac."""
import ctypes,pathlib,struct
B=pathlib.Path(__file__).resolve().parent.parent.parent/'build/juego'; L=ctypes.CDLL(str(B/'liblz.dylib'))
for f in('lz_tam','lz_abre','lz_cierra'): getattr(L,f).restype=ctypes.c_long
L.lz_abre.argtypes=[ctypes.c_char_p,ctypes.c_long,ctypes.c_void_p]; L.lz_cierra.argtypes=[ctypes.c_void_p,ctypes.c_long,ctypes.c_void_p]; L.lz_tam.argtypes=[ctypes.c_char_p]
def abre(b):
    n=L.lz_tam(bytes(b[:8])); d=ctypes.create_string_buffer(n); r=L.lz_abre(bytes(b),len(b),d)
    if r!=n: raise ValueError(f'LZ roto ({r} de {n})')
    return bytearray(d.raw)
def cierra(b):
    s=(ctypes.c_char*len(b)).from_buffer(b) if isinstance(b,bytearray) else ctypes.create_string_buffer(bytes(b),len(b)); d=ctypes.create_string_buffer(len(b)+len(b)//8+16); n=L.lz_cierra(s,len(b),d); return d.raw[:n]
def comprimido(b): return len(b)>8 and b[0] in(0x10,0x11) and 0<L.lz_tam(bytes(b[:8]))<1<<27
def u8(b,sitio=False):
    """[(ruta, desde, tamaño, y si se pide dónde está apuntado)] de un archivo U8 en el orden de la Wii"""
    m,no,ns,do=struct.unpack_from('>4I',b); assert m==0x55AA382D; n=struct.unpack_from('>I',b,no+8)[0]; t=no+12*n; r=[]; pila=[('',n)]
    for i in range(1,n):
        a,o,s=struct.unpack_from('>3I',b,no+12*i); e=b.index(0,t+(a&0xFFFFFF)); nom=b[t+(a&0xFFFFFF):e].decode('cp932')
        while i>=pila[-1][1]: pila.pop()
        p=pila[-1][0]
        if a>>24: pila.append((p+nom+'/',s))
        else: r.append((p+nom,o,s)+((no+12*i,) if sitio else ()))
    return r

"""Las películas del juego (THP) para la 3DS: del tamaño al que se ven y en el formato de port/cine.hpp. Lo hace cine.cpp (libcine.dylib)."""
import ctypes,os,pathlib,subprocess
J=pathlib.Path(__file__).resolve().parent.parent; LIB=J.parent/'build/juego/libcine.dylib'
FUENTES=[J/'datos/cine.cpp',J/'nativo/src/port/cine.cpp']; CABECERAS=[J/'nativo/include/port/cine.hpp']
def hazla():
    M=[f for f in FUENTES+CABECERAS if f.exists()]         # en la aplicación va la biblioteca hecha, sin fuentes ni compilador
    if LIB.exists() and (not M or LIB.stat().st_mtime>max(f.stat().st_mtime for f in M)): return
    t=LIB.with_name(f'libcine.{os.getpid()}.dylib')
    subprocess.run(['clang++','-O2','-std=c++20','-shared','-fvisibility=hidden','-ffp-contract=off','-I',J/'nativo/include',*FUENTES,'-o',t],check=True); os.replace(t,LIB)
hazla(); L=ctypes.CDLL(str(LIB))
L.cine_convierte.argtypes=[ctypes.c_char_p,ctypes.c_char_p,ctypes.c_float,ctypes.c_int,ctypes.c_int,ctypes.POINTER(ctypes.c_int64)]
L.cine_mira.argtypes=[ctypes.c_char_p,ctypes.c_int,ctypes.c_char_p]
MAL=('','no es un THP','ni película ni pista por su tamaño','una imagen de muestra no se lee','una imagen no se lee o no sale igual','no se puede crear','no se puede escribir','los códigos no sirven')
def convierte(de,a,hilos=2):
    """escribe a; devuelve (bytes por imagen, imágenes, dB, dB de la peor)"""
    m=(ctypes.c_int64*4)(); t=pathlib.Path(f'{a}.t')
    n=L.cine_convierte(os.fsencode(de),os.fsencode(t),.7 if 'HINT' in pathlib.Path(de).name else .5,hilos,1,m) # lo gruesos que son los pasos: lo que a este tamaño no se nota
    if n: t.unlink(missing_ok=True); raise ValueError(MAL[n])
    os.replace(t,a); return m[0]//max(m[1],1),m[1],m[2]/100,m[3]/100

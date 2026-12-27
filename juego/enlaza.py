#!/usr/bin/env python3
"""enlaza.py [-r]: enlaza todo el juego ya compilado (objetos.py) con la capa de sistema y las bibliotecas de la 3DS,
sin exigir que esté completo. Escribe build/juego/faltan_real.txt (sin definir) y repetidos.txt (definidos dos veces).
-r añade build/juego/relleno (datos.py). -t: con rastro de llamadas (juego_t.3dsx). -p: para medir cada función (juego_p.3dsx, perfil.py).
-a: con aviso de lecturas mal alineadas (juego_a.3dsx, líneas DESALINEADO del registro)."""
import collections,pathlib,re,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
P=pathlib.Path(__file__).resolve().parent; S=P.parent.parent/'ss'; B=P.parent/'build/juego'; V_='_t' if '-t' in sys.argv else '_p' if '-p' in sys.argv else '_a' if '-a' in sys.argv else ''; O=B/('obj'+V_); OS=B/('sis'+V_); OS.mkdir(parents=True,exist_ok=True)
D=pathlib.Path.home()/'devkitpro'; G=str(D/'devkitARM/bin/arm-none-eabi-g++'); A='-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft'.split()
F=[x for x in re.search(r"^F='(.*)'\.split",(P/'sondeo.py').read_text(),re.M)[1].split() if x not in('-fsyntax-only','-fmax-errors=60')]+'-O2 -ffunction-sections -fdata-sections -c'.split()
def sis(f):
    o=OS/(f.stem+'.o')
    if o.exists() and o.stat().st_mtime>max(x.stat().st_mtime for x in [P/'compat.h',*(P/'sistema').iterdir()]): return o,''
    if f.stem.startswith('nucleo'): c=[G,*A,'-O2','-Wall','-D__3DS__',*(['-DRASTRO'] if V_ in('_t','_a') else []),*(['-DPERFIL'] if V_=='_p' else []),'-ffunction-sections','-I',str(D/'libctru/include'),'-I',str(D/'portlibs/3ds/include'),'-c',str(f),'-o',str(o)]
    else: c=[G,*F,'-include',str(P/'compat.h'),*sum((['-I',str(x)] for x in(P/'nativo/include',P.parent/'render/include',P/'include',B/'gen/include',S/'include',S/'src',S/'build/SOUE01/include')),[]),str(f),'-o',str(o)]
    r=subprocess.run(c,capture_output=True,text=True); return o,r.stderr if r.returncode else ''
# el dibujo: C++20, sin rastro. render/ y el compilador de aspectos de convert/ son los mismos que usa la prueba de dibujo
OG=B/'gpu'; OG.mkdir(exist_ok=True); RD=P.parent/'render'; CV=P.parent/'convert/src'
def sombras():
    S_=[RD/'src/shaders/scene.v.pica',RD/'src/shaders/hand.v.pica']; b=OG/'programs.shbin'; c=OG/'programs.cpp'; q=P.parent/'tools/scene_paths.py'; i=OG/'scene_paths.inc'
    if c.exists() and i.exists() and c.stat().st_mtime>max(x.stat().st_mtime for x in [*S_,q]): return c
    subprocess.run([str(D/'tools/bin/picasso'),'-o',str(b),*map(str,S_)],check=True); subprocess.run([sys.executable,'-I',str(P.parent/'tools/check_pica_shader.py'),str(b)],check=True)
    subprocess.run([sys.executable,'-I',str(q),str(b),str(i)],check=True) # los caminos más usados del programa, sin saltos
    c.write_text('alignas(4) extern const unsigned char wwVertexPrograms[] = {'+','.join(map(str,b.read_bytes()))+'};\nextern const unsigned int wwVertexPrograms_size = sizeof(wwVertexPrograms);\n'); return c
PROGRAMAS=sombras(); CAB=max(x.stat().st_mtime for x in [*(P/'gpu').glob('*.h*'),*RD.rglob('*.h*'),*CV.glob('*.hpp'),OG/'scene_paths.inc'])
def gpu(f):
    o=OG/(f.stem+'.o')
    if o.exists() and o.stat().st_mtime>max(CAB,f.stat().st_mtime): return o,''
    c=[G,*A,'-O2','-g','-Wall','-Wextra','-Wno-missing-field-initializers','-Wno-misleading-indentation','-D__3DS__','-ffunction-sections','-fdata-sections','-fno-short-enums','-mword-relocations','-I',str(D/'libctru/include'),'-I',str(RD/'include'),'-I',str(CV),'-I',str(OG)]
    c+=['-x','c','-fshort-enums'] if f.suffix=='.c' else ['-std=c++20','-fno-rtti',*(['-ffast-math'] if f.parent.name=='src' and f.parent.parent.name=='render' else [])]
    r=subprocess.run([*c,'-c',str(f),'-o',str(o)],capture_output=True,text=True); return o,r.stderr
LG=[PROGRAMAS,*sorted((P/'gpu').glob('*.cpp')),*(RD/'src'/x for x in('device.cpp','painter.cpp','render.cpp','video.cpp','program_words.c')),CV/'look.cpp',CV/'look_check.cpp']
with ThreadPoolExecutor(6) as x: R=list(x.map(sis,sorted((P/'sistema').glob('*.cpp'))))+list(x.map(gpu,LG))
for o,e in R:
    if e: print(o.name,e[:3000])
if any(' error: ' in e for _,e in R): sys.exit('NO SE HA ENLAZADO: hay archivos que no compilan') # con sus objetos viejos parecería hecho
# Las variables globales con constructor se inician en el orden de enlazado: el ejecutable principal como en la Wii (splits.txt) y después los módulos.
# Con otro orden, `static mVec3_c sUp = mVec3_c::Ey;` de un módulo se quedaba en cero.
PUESTO={u:i for i,u in enumerate(re.findall(r'^(\S+)\.\w+:$',(S/'config/SOUE01/splits.txt').read_text(),re.M))}
def puesto(o): k=str(o.relative_to(O/'src').with_suffix('')); return (0 if k.startswith('port/') else 2 if k.startswith('REL/') else 1,PUESTO.get(k,1<<30),k)
L=[str(o) for o,_ in R]+[str(o) for o in sorted(O.rglob('*.o'),key=puesto)]
N='juego'+V_; REL=B/'relleno'; usa='-r' in sys.argv
if usa: L+=[str(REL/'datos.o'),str(REL/'faltas.o')]
(B/'lista.rsp').write_text('\n'.join(f'"{x}"' for x in L)+('\n'+'\n'.join('-Wl,--defsym='+'='.join(l.split()) for l in (REL/'alias.txt').read_text().split('\n') if l) if usa else ''))
# orden.ld (orden.py): lo que más se llama, junto. En la consola ahorra buscar dónde está cada página de código
c=[G,*A,'-specs=3dsx.specs','-Wl,--warn-unresolved-symbols','-Wl,--no-wchar-size-warning','-Wl,--no-enum-size-warning','-Wl,-z,muldefs' if '-e' not in sys.argv else '-Wl,--no-warn-rwx-segments','-Wl,--no-demangle','-Wl,--no-warn-rwx-segments',*([f"-Wl,--section-ordering-file={P/'orden.ld'}"] if (P/'orden.ld').exists() else []),'@'+str(B/'lista.rsp'),'-L',str(D/'libctru/lib'),'-L',str(D/'portlibs/3ds/lib'),'-lz','-lctru','-lm','-o',str(B/f'{N}.elf'),'-Wl,-Map,'+str(B/f'{N}.map')]
e=subprocess.run(c,capture_output=True,text=True,errors='replace').stderr; (B/'enlace.txt').write_text(e)
U=collections.Counter(re.findall(r"undefined reference to `(.*?)'",e)); M=collections.defaultdict(list)
for a,s,b in re.findall(r"ld: (\S.*?):.*?multiple definition of `(.*?)'; (.*?):",e): M[s]+=[a.split('/obj/')[-1],b.split('/obj/')[-1]]
for a,s in re.findall(r"ld: (.*?):.*?multiple definition of `(.*?)'",e): M[s].append(a.split('/obj/')[-1])
(B/('faltan_relleno.txt' if usa else 'faltan_real.txt')).write_text('\n'.join(f'{n} {s}' for s,n in U.most_common())); (B/'repetidos.txt').write_text('\n'.join(s+' '+' '.join(sorted(set(v))) for s,v in sorted(M.items())))
print(len(L),'objetos;',len(U),'sin definir;',len(M),'repetidos; otras líneas:',len([1 for l in e.split('\n') if l and 'undefined reference' not in l and 'multiple definition' not in l and 'in function' not in l]))
if usa and not U:
    T=D/'tools/bin'; q=lambda *a: subprocess.run([str(x) for x in a],check=True)
    q(T/'smdhtool','--create','Skyward Sword 3D','The Legend of Zelda: Skyward Sword','EstebanPdN',P.parent/'assets/icon-48.png',B/'juego.smdh'); q(T/'3dsxtool',B/f'{N}.elf',B/f'{N}.3dsx',f"--smdh={B/'juego.smdh'}")
    print(f'{N}.3dsx',(B/f'{N}.3dsx').stat().st_size)
elif usa: sys.exit(f'FALTAN {len(U)} por definir, así que no sirve para ejecutar: ./rellena.sh') # el enlazador los deja en la dirección 0

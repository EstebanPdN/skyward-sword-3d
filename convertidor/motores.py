#!/usr/bin/env python3
"""motores.py [sistema…] [--solo skyward|windwaker] [-j N]: trae a fuente/engines/ lo último de cada port y lo compila.

  skyward    los conversores de este proyecto tal cual (cadena.json dice cuáles) y sus bibliotecas en C/C++
  windwaker  waker.py y wwconvert, de la carpeta hermana WIND WAKER (solo se lee)

Sistemas: mac-arm64 mac-intel windows-x64 linux-x64 (sin nada, los cuatro). Los de Mac se compilan con Xcode y los otros
con zig, que está en build/convertidor/herramientas/ (o el que diga ZIG). Solo se compila lo que haya cambiado."""
import argparse,concurrent.futures,hashlib,json,os,pathlib,shutil,subprocess,sys
AQUI=pathlib.Path(__file__).resolve().parent; PORT=AQUI.parent; FUENTE=AQUI/'fuente'; B=PORT/'build/convertidor'
def raiz():                            # la carpeta del proyecto: port/ y ramas/ID/ no están a la misma altura
    for p in PORT.parents:
        if (p/'sw.iso').exists(): return p
    return PORT.parent
PROYECTO=raiz(); WAKER=pathlib.Path(os.environ.get('WINDWAKER') or PROYECTO.parent/'WIND WAKER')
ZIG=os.environ.get('ZIG') or str(B/'herramientas/zig/zig')
os.environ.setdefault('ZIG_GLOBAL_CACHE_DIR',str(B/'objetos/zig')) # lo que compila zig para sí no va a la carpeta del usuario
SISTEMAS={'mac-arm64':['-arch','arm64','-mmacosx-version-min=14.0'],'mac-intel':['-arch','x86_64','-mmacosx-version-min=14.0'],
 'windows-x64':['-target','x86_64-windows-gnu','-mcpu=x86_64','-mno-ms-bitfields','-D_FILE_OFFSET_BITS=64','-D_USE_MATH_DEFINES'],
 'linux-x64':['-target','x86_64-linux-gnu.2.28','-mcpu=x86_64']}
def suma(p): return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def orden(sis,cpp):
    if sis.startswith('mac'): return ['/usr/bin/clang++' if cpp else '/usr/bin/clang',*SISTEMAS[sis]]
    if not pathlib.Path(ZIG).exists(): sys.exit(f'falta zig en {ZIG}: bájalo de https://ziglang.org/download o ponlo en ZIG')
    return [ZIG,'c++' if cpp else 'cc',*SISTEMAS[sis],'-UNDEBUG','-fno-sanitize=all'] # como los de Xcode: con sus comprobaciones y sin buscar otras
def corre(o,**k):
    r=subprocess.run([str(x) for x in o],capture_output=True,text=True,**k)
    if r.returncode: sys.exit(' '.join(map(str,o))+'\n'+(r.stderr or r.stdout)[-3000:])
    return r.stdout
def compila(sis,nombre,fuentes,opciones,salida,comparte=False,hilos=4):
    """un programa (o una biblioteca, con comparte) de sus fuentes; no hace nada si nada ha cambiado"""
    fuentes=[pathlib.Path(f) for f in fuentes]; win=sis=='windows-x64'; O=B/'objetos'/sis/nombre; O.mkdir(parents=True,exist_ok=True); antes=[]
    if win: antes=['-include',AQUI/'host/windows.hpp',*(['-include',AQUI/'host/biblioteca.hpp'] if comparte else [])]
    def uno(f):
        cpp=f.suffix!='.c'; o=O/f'{f.stem}_{hashlib.sha256(str(f).encode()).hexdigest()[:6]}.o'; d=o.with_suffix('.d'); L=o.with_suffix('.txt')
        ord_=[*orden(sis,cpp),*(antes if cpp else []),*[x for x in opciones if cpp or not str(x).startswith('-std=c++')],*([] if win else ['-fPIC'] if comparte else []),'-c',f,'-o',o,'-MD','-MF',d]
        t=json.dumps([str(x) for x in ord_])
        if o.exists() and L.exists():
            v=json.loads(L.read_text())
            if v[0]==t and all(pathlib.Path(x).exists() and suma(x)==s for x,s in v[1].items()): return o
        corre(ord_); dep=d.read_text().replace('\\\n',' ').split(':',1)[1] if not win else d.read_text().replace('\\\n',' ').split('.o:',1)[-1]
        dep=[x.replace('\\ ',' ') for x in __import__('re').findall(r'(?:\\ |\S)+',dep)]; dep={x:suma(x) for x in dep if pathlib.Path(x).is_file() and '/zig/' not in x and not x.startswith(('/Library','/Applications'))}
        L.write_text(json.dumps([t,{str(f):suma(f),**dep}])); return o
    if win and not comparte: fuentes.append(AQUI/'host/windows.cpp')
    with concurrent.futures.ThreadPoolExecutor(hilos) as x: H=list(x.map(uno,fuentes))
    cpp=any(f.suffix!='.c' for f in fuentes); extra=[]
    if win and not comparte: corre([ZIG,'rc','/fo',O/'windows.res','--',AQUI/'host/windows.rc'],cwd=AQUI/'host'); extra=[O/'windows.res']
    if win and comparte:               # en Windows hay que nombrar lo que se ofrece: todas las funciones de C que no sean internas
        N=sorted({l.split()[-1] for l in corre(['nm','-g',*H]).splitlines() if ' T ' in l and not l.split()[-1].startswith(('_Z','__','.'))}); (O/'exporta.def').write_text('EXPORTS\n'+'\n'.join(N)+'\n'); extra=[O/'exporta.def']
    marca=O/f'enlace_{hashlib.sha256(str(salida).encode()).hexdigest()[:12]}.txt'; t=json.dumps([[str(x) for x in opciones],[suma(o) for o in [*H,*extra]]])
    if salida.exists() and marca.exists() and marca.read_text()==t+suma(salida): return False
    igual=t; salida.parent.mkdir(parents=True,exist_ok=True); t=salida.with_name(salida.name+'.nuevo')
    final=['-shared'] if comparte else []
    if sis.startswith('mac'):
        final+=['-Wl,-dead_strip'] if not comparte else ['-install_name','@rpath/'+salida.name]
        corre([*orden(sis,cpp),*final,*H,'-o',t]); corre(['strip','-x',t]); corre(['codesign','--force','--sign','-',t])
        for l in corre(['otool','-L',t]).splitlines()[2 if comparte else 1:]:
            if not l.split()[0].startswith(('/usr/lib/','/System/')): sys.exit(f'{salida.name} necesita {l.split()[0]}, que no está en todos los Mac')
    else:
        corre([*orden(sis,cpp),*final,*H,*extra,'-s','-o',t]+([] if win else ['-pthread']))
        if comparte and not win:       # a una biblioteca de Linux le pueden faltar funciones sin que nadie lo diga hasta que se abre
            f=[l.split()[-1] for l in corre(['objdump','-T',t]).splitlines() if '*UND*' in l and l.split()[-1].startswith('_Z')]
            if f: sys.exit(f'a {salida.name} de {sis} le faltan: '+' '.join(f[:8]))
    t.chmod(0o755); os.replace(t,salida); marca.write_text(igual+suma(salida)); print('compilado',sis,salida.name); return True
def copia(a,b):
    if b.exists() and a.read_bytes()==b.read_bytes(): return
    b.parent.mkdir(parents=True,exist_ok=True); shutil.copyfile(a,b); print('nuevo',b.name)
def limpia(E,quedan):
    for p in sorted(E.rglob('*'),reverse=True):
        if p.is_file() and p not in quedan: p.unlink(); print('fuera',p.name)
        elif p.is_dir() and not any(p.iterdir()): p.rmdir()
def firma(E,texto):
    """SOURCES.txt: de dónde sale cada cosa y su suma; lo comprueban las pruebas del convertidor"""
    F=sorted(p for p in E.rglob('*') if p.is_file() and p.name!='SOURCES.txt' and '__pycache__' not in p.parts)
    (E/'SOURCES.txt').write_text(texto.strip()+'\n\nNo file here contains game data.\n\nsha256 of each file:\n'+''.join(f'{suma(p)}  {p.relative_to(E).as_posix()}\n' for p in F))
def lee_cadena():
    """cadena.json, sin las bibliotecas cuyos fuentes aún no están en esta rama"""
    C=json.loads((AQUI/'cadena.json').read_text()); C['native']=[n for n in C['native'] if all(any(PORT.glob(g)) for g in n['sources'])]; return C
def cadena(E,sitios,hilos,quedan=()):
    """en la carpeta E, los conversores de Skyward que dice cadena.json; sitios: {sistema: dónde va cada biblioteca}"""
    C=lee_cadena(); Q=set(quedan)
    for g in C['files']:
        L=sorted(PORT.glob(g))
        if not L: sys.exit(f'cadena.json: no hay {g}')
        for f in L: copia(f,E/f.relative_to(PORT)); Q.add(E/f.relative_to(PORT))
    t=json.dumps(C,indent=2,ensure_ascii=False)+'\n'; Q.add(E/'chain.json'); E.mkdir(parents=True,exist_ok=True)
    if not (E/'chain.json').exists() or (E/'chain.json').read_text()!=t: (E/'chain.json').write_text(t); print('nuevo chain.json')
    for n in C['native']:
        for s,sitio in sitios.items(): o=sitio(n['library']); compila(s,o.stem,fuentes_de(n),opciones_de(n),o,True,hilos); Q.add(o)
    limpia(E,Q); return C
def skyward(sistemas,hilos):
    E=FUENTE/'engines/skyward'; N=[pathlib.Path(n['library']).name for n in lee_cadena()['native']]
    cadena(E,{s:lambda b,s=s:E/'programs'/s/pathlib.Path(b).name for s in sistemas},hilos,{E/'SOURCES.txt',*[E/'programs'/s/n for s in SISTEMAS for n in N]})
    firma(E,"""The converters of the Skyward Sword port, exactly as the port uses them. chain.json lists the steps.
juego       the Python converters. They read the files of the player's own disc.
programs    their native libraries for each target: macOS 14 or later, Windows 10 or later and Linux with glibc 2.28 or later.
            All of them end in .dylib because the converters ask for that name.""")
def fuentes_de(n): return [f for g in n['sources'] for f in sorted(PORT.glob(g))]
def opciones_de(n): return [*n.get('flags',[]),*[x for d in n.get('include',[]) for x in('-I',PORT/d)]]
def windwaker(sistemas,hilos):
    E=FUENTE/'engines/windwaker'; T=WAKER/'Tools/convert'; Q={E/'SOURCES.txt',E/'waker.py',E/'THIRD_PARTY.md'}
    if not T.is_dir(): sys.exit(f'no está la carpeta de Wind Waker: {T}')
    copia(T/'waker.py',E/'waker.py'); copia(WAKER/'THIRD_PARTY.md',E/'THIRD_PARTY.md')
    for s in sistemas:
        compila(s,'wwconvert',sorted((T/'src').glob('*.cpp')),['-std=c++20','-O3','-DNDEBUG','-I',WAKER/'Source/render/include','-I',WAKER/'Source/port/include'],E/'programs'/s/('wwconvert'+'.exe'*(s=='windows-x64')),False,hilos)
    Q|={E/'programs'/s/('wwconvert'+'.exe'*(s=='windows-x64')) for s in SISTEMAS}; limpia(E,Q)
    firma(E,"""The converter of The Wind Waker for New Nintendo 3DS, from Tools/convert of the port's repository.
waker.py    checks the disc, runs the program and verifies data.waker.
programs    wwconvert for each target: macOS 14 or later, Windows 10 version 1903 or later and Linux with glibc 2.28 or later.""")
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter); p.add_argument('sistemas',nargs='*'); p.add_argument('--solo',choices=('skyward','windwaker')); p.add_argument('-j',type=int,default=4); a=p.parse_args()
    S=a.sistemas or list(SISTEMAS)
    if set(S)-set(SISTEMAS): p.error('sistemas: '+' '.join(SISTEMAS))
    if a.solo!='windwaker': skyward(S,a.j)
    if a.solo!='skyward': windwaker(S,a.j)

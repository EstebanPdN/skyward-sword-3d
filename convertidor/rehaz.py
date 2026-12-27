#!/usr/bin/env python3
"""rehaz.py [salida]: data.skyward con los conversores que haya ahora en esta rama. Solo repite lo que haya cambiado.

  salida        ../build/juego/disco.swd si no se dice otra. Si ya existe, solo cambian de sitio en ella los archivos distintos
                (empaqueta.py -s, sobre un clon que la sustituye al final: nunca queda a medias)
  -d DISCO      carpeta con los archivos del disco, o su imagen (datos/disco; si no está, sw.iso)
  -j N          procesos a la vez (4)
  --mira        dice qué repetiría y por qué, y no hace nada
  --todo        olvida lo guardado y lo hace todo de nuevo
  --entero      escribe la salida entera, idéntica byte a byte a la que hace la aplicación
  --cambios BASE ARCHIVO   además, un contenedor solo con lo distinto de BASE: el cambios.skyward de la tarjeta

Es la misma cadena que la aplicación: cadena.json y fuente/skyward.py. Guarda en ../build/convertidor/rehaz/ (se puede borrar):
  cadena/    los conversores, compilados       recibos/   con qué se hizo cada paso: orden, disco, conversores que abrió y lo que salió
  hecho/     los archivos ya convertidos       almacen/   lo que más tarda (comprimir, modelos…), por contenido y versión del conversor
  cache/     lo que averiguan las bibliotecas"""
import argparse,hashlib,json,os,pathlib,platform,shutil,subprocess,sys,time
AQUI=pathlib.Path(__file__).resolve().parent; sys.path[:0]=[str(AQUI),str(AQUI/'fuente')]
import motores,skyward
T=motores.B/'rehaz'; CASA=T/'cadena'; HECHO=T/'hecho'; ALMACEN=T/'almacen'; TOPE=3e9
SISTEMA='mac-arm64' if platform.machine()=='arm64' else 'mac-intel'
def firma(c):
    """de una carpeta o un archivo, sin leerlos: nombres, tamaños y fechas"""
    c=pathlib.Path(c); L=[(r,n,os.stat(f).st_mtime_ns) for r,f,n in skyward.files_of(c)] if c.is_dir() else [(c.name,c.stat().st_size,c.stat().st_mtime_ns)] if c.exists() else []
    return hashlib.sha256(json.dumps(L).encode()).hexdigest() if L else None
def lee(n):
    try: return json.loads((T/'recibos'/f'{n}.json').read_text())
    except (OSError,ValueError): return None
def guarda(n,r): p=T/'recibos'/f'{n}.json'; p.parent.mkdir(parents=True,exist_ok=True); p.with_suffix('.t').write_text(json.dumps(r,indent=1)); os.replace(p.with_suffix('.t'),p)
class Avance:
    def __init__(s): s.que=None; s.d=-1
    def __call__(s,que,parte):
        if que!=s.que: s.fin(); s.que=que; s.d=0; s.t=time.time(); print(f'  {que}',end='',flush=True)
        while int(parte*10)>s.d: s.d+=1; print(f' {s.d*10}',end='',flush=True)
    def fin(s):
        if s.que: print(f' · {time.time()-s.t:.0f} s',flush=True); s.que=None
def motivo(r,orden,disco,sale):
    """por qué hay que repetir un paso; None: no hace falta"""
    if not r: return 'no está hecho'
    if r['orden']!=orden: return 'cambió su orden en cadena.json'
    if r['disco']!=disco: return 'cambió el disco'
    c=[f for f,s in r['usa'].items() if not (CASA/f).exists() or motores.suma(CASA/f)!=s]
    if c: return 'cambió '+', '.join(c[:4])+(f' y {len(c)-4} más' if len(c)>4 else '')
    if r['sale']!=firma(sale): return f'falta o se tocó {sale.name}/'
def origen(a):
    """la carpeta del disco y su firma; una imagen se saca a rehaz/disco"""
    d=pathlib.Path(a.d).absolute() if a.d else next((p for p in(motores.PROYECTO/'datos/disco',motores.PROYECTO/'sw.iso') if p.exists()),None)
    if not d or not d.exists(): sys.exit('no encuentro el disco: dilo con -d')
    if d.is_dir(): d=skyward.folder_files(d); return d,firma(d),lambda *_:d
    s=firma(d)
    def saca(av,log):
        if 'FORGE_NODTOOL' not in os.environ:
            n='nodtool-macos-'+('arm64' if SISTEMA=='mac-arm64' else 'x86_64'); h=[x for x in(motores.B/'cache'/n,*motores.PROYECTO.glob(f'ramas/*/build/convertidor/cache/{n}')) if x.exists()]
            if not h: raise ValueError(f'para leer una imagen hace falta {n} (lo baja fuente/build.py): di dónde está con FORGE_NODTOOL')
            shutil.copyfile(h[0],T/'nodtool'); (T/'nodtool').chmod(0o755); os.environ['FORGE_NODTOOL']=str(T/'nodtool')
        i=skyward.about(d); skyward.right_game(i['id'],i['revision'],i['title']); shutil.rmtree(T/'disco',ignore_errors=True)
        return skyward.extract(d,T/'disco',log,lambda p:av('Reading the disc',p))
    return d,s,saca
def main():
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter,usage='rehaz.py [salida] [-d DISCO] [-j N] [--mira] [--todo] [--entero] [--cambios BASE ARCHIVO]')
    p.add_argument('salida',nargs='?',type=pathlib.Path,default=motores.PORT/'build/juego/disco.swd'); p.add_argument('-d'); p.add_argument('-j',type=int,default=4)
    for x in('--mira','--todo','--entero'): p.add_argument(x,action='store_true')
    p.add_argument('--cambios',nargs=2,type=pathlib.Path,metavar=('BASE','ARCHIVO')); a=p.parse_args(); a.salida=a.salida.absolute(); t0=time.time()
    T.mkdir(parents=True,exist_ok=True); cerrojo=(T/'cerrojo').open('a')
    try: skyward.alone(cerrojo)
    except OSError: sys.exit('ya hay otro rehaz.py en marcha en esta rama')
    if a.todo:
        for c in(HECHO,ALMACEN,T/'recibos'): shutil.rmtree(c,ignore_errors=True)
    C=motores.cadena(CASA,{SISTEMA:lambda b:CASA/b},a.j); av=Avance(); log=(T/'registro.txt').open('w',buffering=1)
    disco,fd,saca=origen(a); ejecutor=motores.suma(AQUI/'fuente/skyward_step.py'); hace=[]
    for paso in C['steps']:
        n=pathlib.Path(paso['run'][0]).stem; sale=HECHO/paso['run'][-1].removeprefix('{made}/'); m=motivo(lee(n),paso['run'],fd,sale)
        print(f"{n}: {m or 'sin cambios'}")
        if m: hace.append((n,paso,sale))
    suelto=[f'{x}' for x in C.get('as_is',[])]; rs=lee('salida') or {}
    def al_dia(): return not hace and rs.get('salida')==str(a.salida) and rs.get('sale')==firma(a.salida) and rs.get('usa')==motores.suma(CASA/C['pack'][0]) and rs.get('suelto')==suelto and rs.get('pasos')==[(lee(pathlib.Path(x['run'][0]).stem) or {}).get('sale') for x in C['steps']] and (rs.get('entero') or not a.entero)
    hay=al_dia(); print(f"{a.salida.name}: {'al día' if hay else 'hay que escribirlo'}")
    if a.mira: return
    try:
        if hace or not hay or a.cambios:
            libre=shutil.disk_usage(T).free; hacen=(4.2e9 if disco.is_file() else 0)+(1.2e9 if hace else 0)+2.2e9
            if libre<hacen: sys.exit(f'hacen falta {hacen/1e9:.0f} GB libres y hay {libre/1e9:.0f}')
        if hace or not hay:
            D=saca(av,log)
            if (lee('disco') or {}).get('firma')!=fd: skyward.check_files(D,lambda p:av('Checking every file of the disc',p)); guarda('disco',{'firma':fd})
        rastro=T/'rastro'; rastro.mkdir(exist_ok=True); cadena=skyward.Chain(CASA,log,cache(C),a.j,store=str(ALMACEN),trace=str(rastro))
        for n,paso,sale in hace:
            shutil.rmtree(rastro,ignore_errors=True); rastro.mkdir(); nuevo=T/'nuevo'; shutil.rmtree(nuevo,ignore_errors=True); nuevo.mkdir()
            cadena.run(paso['run'],lambda s:av(paso['says'],s),fails=paso.get('fails'),disc=D,made=nuevo); av.fin()
            usa=sorted({os.path.relpath(l,os.path.realpath(CASA)) for f in rastro.iterdir() for l in f.read_text().splitlines()})
            shutil.rmtree(sale,ignore_errors=True); sale.parent.mkdir(parents=True,exist_ok=True); os.rename(nuevo/sale.relative_to(HECHO),sale)
            guarda(n,dict(orden=paso['run'],disco=fd,usa={f:motores.suma(CASA/f) for f in usa},sale=firma(sale)))
        if not hay:
            cadena.as_is(D,HECHO); G=cadena.folders(HECHO); parte=a.salida.with_name(a.salida.name+'.part'); a.salida.parent.mkdir(parents=True,exist_ok=True)
            quiero={r.lower() for c in G for r,*_ in skyward.files_of(c)}; sobre=False; parte.unlink(missing_ok=True)
            if a.salida.exists() and not a.entero:
                with a.salida.open('rb') as f:
                    try: I=skyward.index(f); sobran=I.keys()-quiero; sobre=not sobran and min(x for x,_ in I.values())>=1<<18
                    except (ValueError,UnicodeDecodeError): sobran=[]
                if sobran: print('  ya no salen de los conversores, y se quitan:',', '.join(sorted(sobran)[:8]),f'({len(sobran)})')
            if sobre: subprocess.run(['cp','-c',str(a.salida),str(parte)],check=True)
            try: cadena.pack(HECHO,parte,lambda s:av('Writing '+a.salida.name,s),*(['-s'] if sobre else [])); skyward.verify(parte,G,lambda s:av('Reading it back',s)); av.fin(); os.replace(parte,a.salida)
            finally: parte.unlink(missing_ok=True)
            guarda('salida',dict(salida=str(a.salida),sale=firma(a.salida),usa=motores.suma(CASA/C['pack'][0]),suelto=suelto,entero=not sobre,pasos=[lee(pathlib.Path(x['run'][0]).stem)['sale'] for x in C['steps']]))
        if a.cambios: cambios(cadena,av,*a.cambios)
    except (RuntimeError,ValueError,OSError) as e: av.fin(); sys.exit(f'{e}\n(lo que dijeron los conversores: {T/"registro.txt"})')
    finally:
        for c in('nuevo','rastro','disco'): shutil.rmtree(T/c,ignore_errors=True)
    limpia(); print(f'{a.salida}  {a.salida.stat().st_size} bytes · {time.time()-t0:.0f} s')
def cambios(cadena,av,base,sale):
    """contenedor con los archivos que no son como en base"""
    base,sale=base.absolute(),sale.absolute(); F={}; dif=T/'nuevo/cambios'; shutil.rmtree(dif.parent,ignore_errors=True); dif.mkdir(parents=True); n=0
    for c in cadena.folders(HECHO): F.update({r.lower():(f,t) for r,f,t in skyward.files_of(c)})
    with base.open('rb') as b:
        I=skyward.index(b)
        for r,(f,t) in sorted(F.items()):
            av('Comparing with '+base.name,n/len(F)); n+=1
            if r in I and I[r][1]==t:
                b.seek(I[r][0])
                with open(f,'rb') as x:
                    if all(p==b.read(len(p)) for p in iter(lambda:x.read(1<<22),b'')): continue
            (dif/r).parent.mkdir(parents=True,exist_ok=True); os.symlink(f,dif/r)
    av.fin(); quedan=sorted(r for r,*_ in skyward.files_of(dif)); sobran=sorted(I.keys()-F.keys())
    if sobran: print(f'  {base.name} tiene {len(sobran)} que ya no salen y en un cambios.skyward no se pueden quitar: '+', '.join(sobran[:5]))
    if not quedan: print(f'{base.name} ya tiene todo igual: no hace falta {sale.name}'); return
    parte=sale.with_name(sale.name+'.part'); cadena.run([cadena.plan['pack'][0],str(dif),str(parte)],lambda s:None); skyward.verify(parte,[dif]); os.replace(parte,sale)
    print(f'{sale}  {sale.stat().st_size} bytes, {len(quedan)} archivos: '+', '.join(quedan[:6])+(' …' if len(quedan)>6 else ''))
def guardado(C):
    """la carpeta con lo que averiguan los conversores (SW_ASPECTOS…) vale mientras no cambien los fuentes que dice «cache» en cadena.json, o ninguna biblioteca si no lo dice"""
    F=[f for g in C.get('cache',[]) for f in sorted(motores.PORT.glob(g))] or [CASA/n['library'] for n in C['native']]
    return T/'cache'/hashlib.sha256(''.join(motores.suma(f) for f in F).encode()).hexdigest()[:16]
def cache(C):
    d=guardado(C); d.mkdir(parents=True,exist_ok=True)
    for o in d.parent.iterdir(): shutil.rmtree(o) if o!=d else None
    return d
def limpia():
    """lo que hace más que no se usa, cuando el almacén pasa de TOPE"""
    L=sorted((e.stat().st_mtime,e.stat().st_size,e) for e in ALMACEN.rglob('*') if e.is_file()) if ALMACEN.exists() else []; q=sum(x[1] for x in L)
    for _,n,e in L:
        if q<=TOPE: break
        e.unlink(); q-=n
if __name__=='__main__': main()

#!/usr/bin/env python3
"""Resume recorridos de forge.test en New 3DS y compara capturas con la referencia 5:3.

informe_new3ds.py RUN [RUN ...] --referencia carpeta --salida archivo.csv
Cada RUN es el directorio que contiene receipt.json y resultados.csv.
"""
import argparse
import csv
import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'referencia'))
import compara as comp

MARGEN = re.compile(
    r'margen (\S+): muestras (\d+), FPS ([\d.]+), libre ([-\d.]+), coste_p95 ([\d.]+), '
    r'intervalo_p95 ([\d.]+), sobre20 (\d+), VRAM_KB (\d+) (\d+), desalineadas (\d+), perdidas (\d+)')
EXTRA = 'muestras fps libre_pct coste_p95_ms intervalo_p95_ms sobre_20_ms vram_tex_kb vram_geom_kb desalineadas perdidas'.split()
CAMPOS = 'id escenario sala capa entrada noche pasos fps libre_pct logica montaje gpu sonido_ms libre_registrado_pct logica_peor montaje_peor gpu_peor triangulos dibujos carga_s lineal_kb sin_sitio sin_hacer nota'.split()
SONIDO = re.compile(r'^resultado (\S+): .*?sonido ([0-9.]+) \(', re.M)
LCD = re.compile(r'^lcd (\S+) (.+)$', re.M)
PANTALLA = dict(modo='modo_hz', pasos='pasos_lcd', logica_hz='simulacion_hz',
                nuevos='presentadas', fps='fps_lcd', repetidos='refrescos_repetidos',
                intermedios='intermedias', gpu_ms='gpu_por_imagen_ms',
                montaje_ms='montaje_por_imagen_ms', sobre10='gpu_o_montaje_sobre_10ms',
                margen60='margen_a_60_pct', espera_ms='espera_render_ms')
EQUIPO = re.compile(r'^equipo (\S+)_([0-9]+) (.+)$', re.M)
PROYECCION = re.compile(r'^proyeccion (\S+) vistas=(\d+) diferencia_pct=([0-9.]+)', re.M)


def verifica(run):
    recibo = json.loads((run / 'receipt.json').read_text())
    if not recibo['console']['model'].lower().startswith('new'):
        raise ValueError(f'{run} no procede de New 3DS')
    for nombre, info in recibo['files'].items():
        ruta = run / nombre
        if ruta.suffix in ('.csv', '.png', '.txt', '.swv'):
            with ruta.open('rb') as f:
                if hashlib.file_digest(f, 'sha256').hexdigest() != info['sha256']:
                    raise ValueError(f'No coincide la huella de {ruta}')
    return recibo


def ssim_luz(a, b):
    """SSIM de luminancia, ventana uniforme de 7×7 sin relleno, rango 0–255."""
    np = comp.np
    def media(v):
        t = np.pad(v, ((1, 0), (1, 0))).cumsum(axis=0).cumsum(axis=1)
        return (t[7:, 7:] - t[7:, :-7] - t[:-7, 7:] + t[:-7, :-7]) / 49
    x, y = comp.luz(a), comp.luz(b)
    u, v = media(x), media(y)
    c1, c2 = (0.01 * 255)**2, (0.03 * 255)**2
    var = (media(x*x + y*y) - u*u - v*v) * (49 / 48)
    cov = (media(x*y) - u*v) * (49 / 48)
    return float((((2*u*v + c1) * (2*cov + c2)) /
                  ((u*u + v*v + c1) * (var + c2))).mean())


def fotos(run, nombre, ref, original, posiciones, alias):
    pares = iguales = usadas = fuera = sin_ref = 0
    errores, similitudes = [], []
    for foto in sorted(run.glob(f'{nombre}_*.png')):
        k = foto.stem
        if k.rsplit('_', 1)[0] != nombre or not k.rsplit('_', 1)[1].isdigit():
            continue
        clave = alias.get(nombre, nombre) + '_' + k.rsplit('_', 1)[1]
        referencia = ref / 'original' / (clave + '.png')
        if not referencia.exists():
            sin_ref += 1
            continue
        pares += 1
        a, b = comp.lee(referencia), comp.lee(foto)
        iguales += int(comp.np.array_equal(a, b))
        if clave not in original or k not in posiciones:
            continue
        if comp.logica(original[clave], posiciones[k])['mal']:
            fuera += 1
            continue
        usadas += 1
        errores.append(float(comp.np.abs(a - b).mean()))
        similitudes.append(ssim_luz(a, b))
    return dict(pares=pares, identicas=iguales, posicion_comparable=usadas, otra_posicion=fuera,
                sin_posicion=pares-usadas-fuera, sin_referencia=sin_ref,
                ssim_luz_media=round(sum(similitudes)/usadas, 6) if usadas else '',
                ssim_luz_min=round(min(similitudes), 6) if usadas else '',
                error_rgb_0_255=round(sum(errores)/usadas, 3) if usadas else '')


def filas(run, ref, original, alias, consola=None):
    recibo = verifica(run)
    if consola and recibo['console']['id'] != consola:
        raise ValueError(f'{run} no procede de la consola {consola}')
    datos = run / 'resultados.csv'
    posiciones = comp.sitios(datos)
    medidas, audio, pantalla, equipo = {}, {}, {}, {}
    perfiladas = set()
    for log in run.glob('log_*.txt'):
        texto = log.read_text(errors='replace')
        perfiladas.update(re.findall(r'^perfil (\S+) [0-9]+$', texto, re.M))
        audio.update(SONIDO.findall(texto))
        for nombre, *v in MARGEN.findall(texto):
            medidas[nombre] = dict(zip(EXTRA, v))
        for nombre, linea in LCD.findall(texto):
            valores = dict(kv.split('=', 1) for kv in linea.split() if '=' in kv)
            pantalla.setdefault(nombre, {}).update({c: valores[k] for k, c in PANTALLA.items() if k in valores})
        for nombre, vistas, error in PROYECCION.findall(texto):
            pantalla.setdefault(nombre, {}).update(proyecciones=vistas, desigualdad_ejes_pct=error if int(vistas) else '')
        for nombre, paso, linea in EQUIPO.findall(texto):
            equipo.setdefault(nombre, []).append(f'{paso} {linea}')
    with datos.open(encoding='utf-8', errors='replace') as archivo:
        for r in csv.DictReader(archivo, delimiter=';'):
            nombre = r['id']
            d = {c: r.get(c, '') for c in CAMPOS}
            if not r['nota']:
                d.update(medidas.get(nombre, {}))
                d.update(pantalla.get(nombre, {}))
                d['equipo_por_paso'] = ' / '.join(equipo.get(nombre, []))
                d['libre_registrado_pct'] = d['libre_pct']
                if nombre in audio:
                    # Older builds left out sound. Never report a larger
                    # margin than the mixer allows, even for those runs.
                    d['sonido_ms'] = audio[nombre]
                    estimacion = round(100 - 3 * float(audio[nombre]), 2)
                    # The sound log rounds to 0.1 ms. Prefer the console's
                    # higher precision inside that rounding interval.
                    if estimacion + 0.15 < float(d['libre_pct']):
                        d['libre_pct'] = estimacion
                    if 'margen_a_60_pct' in d:
                        # Mixer and command builder share a core. Adding both
                        # elapsed times can count overlapping waits twice.
                        carga = float(d['montaje_por_imagen_ms']) + float(d['sonido_ms']) / 2
                        d['margen_60_conservador_pct'] = min(float(d['margen_a_60_pct']), round(100 - 6*carga, 2))
            else:
                # Tras una interrupción la ventana puede pertenecer a otra sala.
                for c in 'fps libre_pct logica montaje gpu logica_peor montaje_peor gpu_peor'.split():
                    d[c] = ''
            if nombre in perfiladas:
                d['perfil_gpu'] = 'sí'
                for k in (*EXTRA, *PANTALLA.values(), 'fps', 'margen_60_conservador_pct',
                          'logica', 'montaje', 'gpu', 'sonido_ms', 'libre_registrado_pct',
                          'logica_peor', 'montaje_peor', 'gpu_peor'):
                    d[k] = ''
            d.update(fotos(run, nombre, ref, original, posiciones, alias))
            d['referencia'] = alias.get(nombre, nombre)
            d.update(run=recibo['run'], cia_sha256=recibo['cia_sha256'],
                     source_sha256=recibo.get('source_sha256', ''), consola=recibo['console'].get('id', ''))
            yield d


def seleccion(filas, lista):
    """Conserva el último intento por entrada, también si ese intento falló."""
    por_id = {d['id']: d for d in filas}
    elegidas = []
    vistas = set()
    for i, linea in enumerate(lista.read_text(encoding='utf-8-sig').splitlines(), 1):
        campos = linea.partition('#')[0].split()
        if not campos:
            continue
        nombre = campos[0]
        if len(campos) < 7 or nombre in vistas or nombre not in por_id:
            raise ValueError(f'{lista}:{i} entrada incompleta, repetida o sin resultado: {nombre}')
        d = por_id[nombre]
        if [d[k] for k in CAMPOS[1:6]] != campos[1:6]:
            raise ValueError(f'{lista}:{i} no coincide la ubicación de {nombre}')
        vistas.add(nombre)
        elegidas.append(d)
    if not elegidas:
        raise ValueError(f'{lista} no contiene escenas')
    return elegidas


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('runs', type=Path, nargs='+')
    p.add_argument('--referencia', type=Path, required=True)
    p.add_argument('--salida', type=Path, required=True)
    p.add_argument('--consola', help='Exige este ID en todos los recibos')
    p.add_argument('--seleccion', type=Path, help='Una fila por escena de esta lista, en su orden')
    p.add_argument('--prefijo', default='', help='Prefijo de las referencias nuevas, p. ej. disco_')
    p.add_argument('--alias', action='append', default=[], metavar='PRUEBA=REFERENCIA',
                   help='Para repetir una toma bajo otro nombre con los mismos controles y cámara')
    a = p.parse_args()
    alias = dict(par.split('=', 1) for par in a.alias)
    original = comp.sitios(a.referencia / 'donde.txt')
    if a.prefijo:
        for clave in original:
            if clave.startswith(a.prefijo):
                ref = clave.rsplit('_', 1)[0]
                alias.setdefault(ref[len(a.prefijo):], ref)
    todas = []
    for run in a.runs:
        serie = list(filas(run, a.referencia, original, alias, a.consola))
        buenas = [d for d in serie if d['fps']]
        lcd = [d for d in buenas if d.get('fps_lcd')]
        print(run.name, sum(not d['nota'] for d in serie), 'de', len(serie), 'sin fallo')
        if any(d.get('perfil_gpu') for d in serie):
            print('Se excluyen del rendimiento las vistas perfiladas por llamada.')
        if lcd:
            continuas = [d for d in lcd if not int(d['refrescos_repetidos']) and float(d['fps_lcd']) >= 59]
            margen = [d for d in continuas if d.get('margen_60_conservador_pct') is not None
                      and d['margen_60_conservador_pct'] >= 40]
            print('Sin repetir refrescos a 59 Hz o más', len(continuas), 'de', len(lcd),
                  'con margen conservador de 40 % o más', len(margen),
                  'sin picos de GPU o montaje sobre 10 ms',
                  sum(d.get('gpu_o_montaje_sobre_10ms') == '0' for d in margen))
        else:
            print('Sin mediciones de pantalla. Margen medio de 40 % o más a 30 Hz en',
                  sum(float(d['libre_pct']) >= 40 for d in buenas), 'escenas')
        print({k:sum(d[k] for d in serie) for k in ('pares','identicas','posicion_comparable','otra_posicion','sin_posicion','sin_referencia')})
        todas.extend(serie)
    if a.seleccion:
        todas = seleccion(todas, a.seleccion)
        print('Selección', len(todas), 'entradas de', len({d['run'] for d in todas}), 'ejecuciones')
    columnas = list(dict.fromkeys(CAMPOS + EXTRA + list(PANTALLA.values()) + ['equipo_por_paso'] +
                                    [k for fila in todas for k in fila]))
    with a.salida.open('w', encoding='utf-8-sig', newline='') as f:
        w = csv.DictWriter(f, columnas, delimiter=';')
        w.writeheader()
        w.writerows(todas)


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""compara.py: the port's pictures against the original's, to find what is wrong and where.

  compara.py fotos_del_port/ [-l lista.txt] [-o salida/] [-n sheets] [-d what_the_port_tells.txt] [ids or parts of the list...]
  compara.py original.png port.png [salida.png]

Besides, where Link and the camera are in each picture (logica.txt): the original's donde.txt and actores.txt against what the port tells, in
any .txt, .log or .csv of its folder or of the one above (-d other_file): the lines of donde() of its recorrido.cpp, "<id>_<step> actores: 12x3 ..."
and the column "momentos" of resultados.csv. What is more than 5 units away is another place or moment: look at that before the drawing.

Pairs <id>_<step>.png, .bmp or .raw (400x240x3, rows from the bottom, blue green red) with build/referencia/original/<id>_<step>.png.
Writes a sheet for each scene (original | port | difference x3, with its zones), peores.png and tabla.txt, worst first (OTRO SITIO: the place does
not agree, so neither can the picture):
  nota     0 the same, 100 nothing alike: colour, shapes and worst place    dif    mean difference of a pixel, 0 to 255
  mundo    the same without the places of the markers (hearts, buttons)      luz    how much brighter (+) or darker (-) the port is
  color    red, green and blue against the light: (+4 -1 -3) is reddish      contraste  1 the same, under 1 washed out
  falta    % of the original's edges the port does not have                  sobra  % of the port's edges the original does not have
  mueve    pixels the port is shifted to the right and down                  zonas  the worst ones: A1 is top left, H5 bottom right
"""
import os, pathlib, re, sys
sys.dont_write_bytecode = True
try:
    import numpy as np
    from PIL import Image, ImageDraw
except ImportError:
    for p in sorted((pathlib.Path.home() / '.cache/codex-runtimes').glob('*/dependencies/python/bin/python3')):
        if sys.executable != str(p): os.execv(str(p), [str(p), *sys.argv])
    raise SystemExit('hace falta un Python con numpy y Pillow')

AQUI = pathlib.Path(__file__).resolve().parent
OBRA = AQUI.parent / 'build/referencia'
W, H, ZX, ZY = 400, 240, 8, 5
MARCAS = [(0, 12, 105, 52), (335, 78, 400, 240), (0, 188, 85, 240)]   # hearts and rupees, the remote's buttons, the nunchuk's


def lee(f):
    f = pathlib.Path(f)
    if f.suffix == '.raw': return np.frombuffer(f.read_bytes()[:W * H * 3], np.uint8).reshape(H, W, 3)[::-1, :, ::-1].astype(np.float32)
    i = Image.open(f).convert('RGB')
    if i.size == (404, 244): i = i.crop((0, 0, W, H))   # a picture out of fotos.py
    if i.size != (W, H): i = i.resize((W, H), Image.BOX)
    return np.asarray(i, np.float32)


luz = lambda a: a @ np.array([0.299, 0.587, 0.114], np.float32)


def bordes(y):
    y = (y + np.roll(y, 1, 0) + np.roll(y, 1, 1) + np.roll(np.roll(y, 1, 0), 1, 1)) / 4
    gx, gy = np.zeros_like(y), np.zeros_like(y)
    gx[:, 1:-1] = y[:, 2:] - y[:, :-2]; gy[1:-1] = y[2:] - y[:-2]
    return np.hypot(gx, gy)


def engorda(m, r=2):
    s = m.copy()
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1): s |= np.roll(np.roll(m, dy, 0), dx, 1)
    return s


def desfase(a, b, r=6):
    """How far b is shifted from a, from their edges (so that light and colour do not count). At the limit it is another view, not a shift."""
    ea, eb = bordes(a), bordes(b); ea, eb = ea - ea.mean(), eb - eb.mean()
    c = np.fft.irfft2(np.conj(np.fft.rfft2(ea)) * np.fft.rfft2(eb), s=ea.shape)
    v = np.roll(np.roll(c, r, 0), r, 1)[:2 * r + 1, :2 * r + 1]; y, x = np.unravel_index(v.argmax(), v.shape)
    return (int(x) - r, int(y) - r) if v.max() > 1.03 * v[r, r] and v.max() > 0 and 0 < x < 2 * r and 0 < y < 2 * r else (0, 0)


def grupos(m, celda=8):
    """Boxes (x0, y0, x1, y1, share of the picture) of the places where m holds in most of the pixels."""
    g = m[:H // celda * celda, :W // celda * celda].reshape(H // celda, celda, W // celda, celda).mean((1, 3)) > 0.5; visto, r = np.zeros_like(g), []
    for y, x in zip(*np.nonzero(g)):
        if visto[y, x]: continue
        pila, c = [(y, x)], []; visto[y, x] = True
        while pila:
            j, i = pila.pop(); c.append((j, i))
            for v, u in ((j + 1, i), (j - 1, i), (j, i + 1), (j, i - 1)):
                if 0 <= v < g.shape[0] and 0 <= u < g.shape[1] and g[v, u] and not visto[v, u]: visto[v, u] = True; pila.append((v, u))
        if len(c) >= 4:
            ys, xs = zip(*c); r.append((*(int(v) * celda for v in (min(xs), min(ys), max(xs) + 1, max(ys) + 1)), len(c) / g.size))
    return sorted(r, key=lambda b: -b[4])


def mide(a, b):
    """a the original, b the port."""
    d = np.abs(a - b); p = d.mean(2); ya, yb = luz(a), luz(b); r = dict(dif=float(p.mean()), distintos=float((d.max(2) > 16).mean() * 100))
    fuera = np.ones((H, W), bool)
    for x0, y0, x1, y1 in MARCAS: fuera[y0:y1, x0:x1] = False
    r['mundo'] = float(p[fuera].mean()); r['luz'] = float((yb - ya).mean())
    r['color'] = tuple(float(v) for v in (b - a).reshape(-1, 3).mean(0) - r['luz'])
    sa, sb = ya.std(), yb.std(); r['contraste'] = float(sb / sa) if sa > 1 else 1.0
    r['mueve'] = desfase(ya, yb)
    # the shapes: the light of the port is first brought to the original's, so that a darker picture does not lose its edges
    ea, eb = bordes(ya), bordes((yb - yb.mean()) * (sa / sb if sb > 1 else 1)); u = max(10.0, float(np.percentile(ea, 85)))
    fa, fb = ea > u, eb > u; r['falta'] = float((fa & ~engorda(eb > u * 0.5)).sum() / max(fa.sum(), 1) * 100); r['sobra'] = float((fb & ~engorda(ea > u * 0.5)).sum() / max(fb.sum(), 1) * 100)
    # what is still different once light and colour are taken away: things that are missing, extra or misplaced
    ga, gb = a.std((0, 1)), b.std((0, 1)); c = (b - b.mean((0, 1))) * np.where(gb > 1, np.clip(ga / np.maximum(gb, 1), 0.25, 4), 1) + a.mean((0, 1))
    resto = np.abs(a - c).mean(2); cajas = []
    for x0, y0, x1, y1, parte in grupos(resto > 36)[:6]:
        t = (slice(y0, y1), slice(x0, x1)); ma, mb = ea[t].mean(), eb[t].mean()
        cajas.append((x0, y0, x1, y1, parte, 'falta' if ma > 1.5 * mb else 'sobra' if mb > 1.5 * ma else 'distinto'))
    r['cajas'] = cajas; r['resto'] = float(resto.mean())
    z = p.reshape(ZY, H // ZY, ZX, W // ZX).mean((1, 3)); r['z'] = z
    r['zonas'] = [f'{"ABCDEFGH"[i % ZX]}{i // ZX + 1}' for i in np.argsort(-z, None)[:3] if z.flat[i] > 6]
    r['vacia'] = bool(sb < 2 and sa > 6)
    # a third each: colour of the whole, shapes, and the worst place, so that one missing thing counts in a good picture
    sitio = max(min(100.0, float(z.max()) * 1.6), min(100.0, 500 * sum(c[4] for c in cajas)))
    r['nota'] = (min(100.0, r['dif'] * 1.6) + 0.6 * r['falta'] + 0.4 * r['sobra'] + sitio) / 3
    return r


# ---- Where everything is ----
CERCA = 5.0   # units
N = r'(-?[\d.]+)'
LINEA = re.compile(rf"(\S+_\d+): (?:Link en {N} {N} {N}, sala (-?\d+), accion (-?\d+); |sin Link; )(?:evento '([^']*)'[^;]*|sin evento)(?:; camara {N} {N} {N} mira {N} {N} {N})?(.*)")
MOMENTO = re.compile(rf"(\d+): (?:sin evento|evento (\S+)[^,]*?.*?), (?:Link (-?\d+) en sala (-?\d+), {N} {N} {N}|sin Link)[^,]*(?:, camara {N} {N} {N} a {N} {N} {N})?(?: azar ([0-9a-f]{{8}}))?")
ACTORES = re.compile(r"(\S+_\d+)(?: actores)?: ((?:\d+x\d+ ?)+)$")


def sitios(f):
    """What a file tells: {id_step: {link, sala, accion, evento, ojo, mira, campo, actores, perfiles}}"""
    r = {}; tres = lambda v: tuple(map(float, v)) if v[0] is not None else None
    try: L = pathlib.Path(f).read_text('utf-8', 'replace').splitlines()
    except OSError: return r
    quien = None
    for l in L:
        if f.suffix == '.csv':
            c = l.split(';')
            if quien is None: quien = c; continue
            if 'momentos' not in quien: break
            for m in MOMENTO.finditer(c[quien.index('momentos')] if len(c) > quien.index('momentos') else ''):
                k, ev, ac, sa, *v = m.groups(); r[f'{c[0]}_{k}'] = dict(link=tres(v[:3]), sala=sa, accion=ac, evento=ev, ojo=tres(v[3:6]), mira=tres(v[6:9]))
                if v[9]: r[f'{c[0]}_{k}']['azar'] = int(v[9], 16)
        elif m := ACTORES.search(l.strip()): r.setdefault(m[1], {})['perfiles'] = {int(a): int(b) for a, b in (x.split('x') for x in m[2].split())}
        elif m := LINEA.search(l):
            k, *v = m.groups(); e = r.setdefault(k, {}); e.update(link=tres(v[:3]), sala=v[3], accion=v[4], evento=v[5], ojo=tres(v[6:9]), mira=tres(v[9:12]))
            for q in ('campo', 'actores'):
                if x := re.search(rf'{q} {N}', v[12]): e[q] = float(x[1])
            if x := re.search(r'azar ([0-9a-f]{8})', v[12]): e['azar'] = int(x[1], 16)
    return r


def tiradas(a, b, tope=100000):
    """How many numbers the game's chance (cM::rnd) gives to go from a to b."""
    for n in range(tope):
        if a == b: return n
        p = a * 0x19660D; bajo = (p & 0xFFFFFFFF) + 0x3C6EF35F; a = (bajo & 0xFFFFFFFF) + (p >> 32) + (bajo >> 32) & 0xFFFFFFFF


def logica(a, b):
    """a the original, b the port: how far each thing is, and the rest that does not agree."""
    lejos = lambda q: float(np.linalg.norm(np.subtract(a[q], b[q]))) if a.get(q) and b.get(q) else 0.0 if not a.get(q) and not b.get(q) else float('inf')
    r = {q: lejos(q) for q in ('link', 'ojo', 'mira')}; r['mal'] = max(r.values()) > CERCA; v = []
    for q, n in (('link', 'Link'), ('ojo', 'camara'), ('mira', 'mira')):
        if r[q] == float('inf'): v.append(f'{n}: solo en el {"original" if a.get(q) else "port"}')
        elif r[q] > CERCA: v.append(f'{n} a {r[q]:.0f} (%.0f %.0f %.0f; port %.0f %.0f %.0f)' % (*a[q], *b[q]))
    for q in ('sala', 'accion', 'evento'):
        if a.get(q) != b.get(q): v.append(f"{q} {a.get(q) or '-'}, port {b.get(q) or '-'}")
    if a.get('campo') and b.get('campo') and abs(a['campo'] - b['campo']) > 0.5: v.append(f"campo {a['campo']:.0f}, port {b['campo']:.0f}")
    if a.get('azar', b.get('azar')) != b.get('azar', a.get('azar')):
        mas, menos = tiradas(a['azar'], b['azar']), tiradas(b['azar'], a['azar']); v.append(f'azar: el port ha sacado {mas or menos} números {"más" if mas else "menos"}' if mas or menos else 'azar distinto')
    if 'perfiles' in a and 'perfiles' in b:
        pa, pb = a['perfiles'], b['perfiles']; d = {p: pb.get(p, 0) - pa.get(p, 0) for p in {*pa, *pb}}
        for que, s in (('faltan', -1), ('sobran', 1)):
            if x := [f'{nombre(p)}' + (f' x{abs(n)}' if abs(n) > 1 else '') for p, n in sorted(d.items()) if n * s > 0]: v.append(f'{que} ' + ', '.join(x))
    elif 'actores' in a and 'actores' in b and a['actores'] != b['actores']: v.append(f"actores {a['actores']:.0f}, port {b['actores']:.0f}")
    r['texto'] = '; '.join(v); return r


PERFILES = {}


def nombre(p):
    if not PERFILES:
        PERFILES[-1] = ''; h = next((h for h in (x / 'ss/include/f/f_profile_name.h' for x in AQUI.parents) if h.exists()), None)
        if h: PERFILES.update((int(a), b) for a, b in re.findall(r'/\* (\d+) \(0x\w+\) \*/\s*(\w+)', h.read_text('utf-8', 'replace')))
    return PERFILES.get(p, f'perfil {p}')


def texto(r):
    c = ' '.join(f'{v:+.0f}' for v in r['color']); m = '' if r['mueve'] == (0, 0) else '  mueve %+d %+d' % r['mueve']
    return (f"nota {r['nota']:.0f}  dif {r['dif']:.1f}  mundo {r['mundo']:.1f}  luz {r['luz']:+.0f}  color ({c})  contraste {r['contraste']:.2f}  "
            f"falta {r['falta']:.0f}%  sobra {r['sobra']:.0f}%{m}  zonas {' '.join(r['zonas']) or '-'}" + ('  VACÍA' if r['vacia'] else ''))


def fila(nombre, a, b, r, sitio=None):
    L = Image.new('RGB', (3 * (W + 4), H + 28), (40, 40, 60)); d = ImageDraw.Draw(L)
    d.text((2, 1), f'{nombre}    original | port | diferencia x3', fill=(255, 255, 0))
    if sitio and sitio['texto']: d.text((330, 1), sitio['texto'][:150], fill=(255, 90, 90) if sitio['mal'] else (150, 200, 255))
    d.text((2, 14), texto(r), fill=(220, 220, 220))
    for k, v in enumerate((a, b, np.clip(np.abs(a - b) * 3, 0, 255))): L.paste(Image.fromarray(v.astype(np.uint8)), (k * (W + 4), 28))
    x = 2 * (W + 4)
    for i in range(1, ZX): d.line((x + i * W // ZX, 28, x + i * W // ZX, 27 + H), fill=(70, 70, 70))
    for j in range(1, ZY): d.line((x, 28 + j * H // ZY, x + W - 1, 28 + j * H // ZY), fill=(70, 70, 70))
    for x0, y0, x1, y1, _, que in r['cajas']:
        for k in (1, 2): d.rectangle((k * (W + 4) + x0, 28 + y0, k * (W + 4) + x1 - 1, 27 + y1), outline={'falta': (255, 60, 60), 'sobra': (60, 200, 255), 'distinto': (255, 200, 0)}[que])
    return L


def junta(F):
    L = Image.new('RGB', (F[0].width, sum(f.height + 4 for f in F)), (0, 0, 0)); y = 0
    for f in F: L.paste(f, (0, y)); y += f.height + 4
    return L


def main():
    a = sys.argv[1:]; o = {'-l': None, '-o': str(OBRA / 'compara'), '-n': '12', '-d': None}
    for k in o:
        if k in a: i = a.index(k); o[k] = a[i + 1]; del a[i:i + 2]
    if not a: raise SystemExit(__doc__)
    if pathlib.Path(a[0]).is_file():
        x, y = lee(a[0]), lee(a[1]); r = mide(x, y); print(texto(r))
        for c in r['cajas']: print('  %s en (%d, %d)-(%d, %d), %.1f %% de la imagen' % (c[5], *c[:4], c[4] * 100))
        if len(a) > 2: fila(pathlib.Path(a[1]).stem, x, y, r).save(a[2])
        return
    port, orig, sale = pathlib.Path(a[0]), OBRA / 'original', pathlib.Path(o['-o']); sale.mkdir(parents=True, exist_ok=True)
    hay = {f.stem: f for e in ('raw', 'bmp', 'png') for f in port.glob(f'*_*.{e}')}
    quiere = None
    if o['-l']:
        import original
        quiere = {f"{e['id']}_{k}" for e in original.elige(original.lee(o['-l']), a[1:]) for k in e['fotos']}
    elif a[1:]: hay = {k: f for k, f in hay.items() if any(re.fullmatch(x.replace('*', '.*'), k.rsplit('_', 1)[0]) for x in a[1:])}
    A, B, Q = {}, {}, {}
    for f in (OBRA / 'donde.txt', OBRA / 'actores.txt'):
        for k, v in sitios(f).items(): A.setdefault(k, {}).update(v)
    F = [f for c in (port.resolve().parent, port) for f in sorted(c.glob('*')) if f.suffix in ('.txt', '.log', '.csv') and c != OBRA]
    for f in sorted(F, key=lambda f: f.stat().st_mtime) + ([pathlib.Path(o['-d'])] if o['-d'] else []):   # the newest one counts
        for k, v in sitios(f).items(): B.setdefault(k, {}).update({q: x for q, x in v.items() if x is not None or q in ('link', 'evento')})
    for k in sorted(set(A) & set(B)):
        if (quiere is None or k in quiere) and (not a[1:] or o['-l'] or any(re.fullmatch(x.replace('*', '.*'), k.rsplit('_', 1)[0]) for x in a[1:])): Q[k] = logica(A[k], B[k])
    if Q:
        O = sorted(Q, key=lambda k: (-max(min(Q[k][q], 1e6) for q in ('link', 'ojo', 'mira')), k)); mal = [k for k in O if Q[k]['mal']]
        with open(sale / 'logica.txt', 'w', encoding='utf-8') as f:
            f.write(f'Link o la cámara a más de {CERCA:.0f} unidades del original ({len(mal)} de {len(O)} fotos):\n' + ''.join(f"  {k}: {Q[k]['texto']}\n" for k in mal))
            f.write('\nEn su sitio, con otras diferencias:\n' + ''.join(f"  {k}: {Q[k]['texto']}\n" for k in O if not Q[k]['mal'] and Q[k]['texto']))
            f.write('\nTodo igual: ' + (' '.join(k for k in O if not Q[k]['texto']) or '-') + '\n')
        print(f"Sitios: {len(O)} fotos con apunte en los dos lados; en {len(mal)} Link o la cámara difieren en más de {CERCA:.0f} unidades. {sale / 'logica.txt'}")
        for k in mal[:15]: print(f"  {k}: {Q[k]['texto'][:230]}")
    R, sin, por = [], [], {}
    for k in sorted(hay):
        if not (orig / f'{k}.png').exists(): sin.append(k); continue
        if quiere is not None and k not in quiere: continue
        x, y = lee(orig / f'{k}.png'), lee(hay[k]); r = mide(x, y); R.append((r['nota'], k, r)); por.setdefault(k.rsplit('_', 1)[0], []).append((int(k.rsplit('_', 1)[1]), k, x, y, r))
    if not R: raise SystemExit(f'ninguna pareja: {len(hay)} fotos en {port}, {len(sin)} sin original')
    R.sort(key=lambda t: -t[0]); filas = {}
    for i, v in por.items(): junta([fila(k, x, y, r, Q.get(k)) for _, k, x, y, r in sorted(v, key=lambda t: t[0])]).save(sale / f'{i}.png')
    for _, k, r in R[:int(o['-n'])]: filas[k] = fila(k, lee(orig / f'{k}.png'), lee(hay[k]), r, Q.get(k))
    junta(list(filas.values())).save(sale / 'peores.png')
    ancho = max(len(k) for _, k, _ in R)
    with open(sale / 'tabla.txt', 'w', encoding='utf-8') as f:
        for _, k, r in R:
            f.write(f"{k:{ancho}}  {texto(r)}{'  OTRO SITIO' if k in Q and Q[k]['mal'] else ''}\n")
            for c in r['cajas'][:3]: f.write(f'{"":{ancho}}    %s en (%d, %d)-(%d, %d), %.1f %%\n' % (c[5], *c[:4], c[4] * 100))
        if quiere is not None:
            nada = sorted(quiere - set(hay)); f.write(f'\nSin foto del port ({len(nada)}): {" ".join(nada)}\n' if nada else '')
        if sin: f.write(f'\nSin foto del original ({len(sin)}): {" ".join(sin)}\n')
    print(f"{len(R)} parejas en {len(por)} escenas; nota media {sum(t[0] for t in R) / len(R):.1f}; {len(sin)} sin original. {sale / 'tabla.txt'}")
    for _, k, r in R[:10]: print(f"  {k:{ancho}}  {texto(r)}{'  OTRO SITIO' if k in Q and Q[k]['mal'] else ''}")


if __name__ == '__main__': main()

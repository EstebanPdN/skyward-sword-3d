#!/usr/bin/env python3
"""disco.py: what stages, rooms, layers and entrances the disc has, read from its own stage files (big-endian, datos/disco/Stage).

  disco.py mira [STAGE...]    a line per room: its layers with something in them, its entrances and who leads there
  disco.py todas              the scenes of the whole game in the common format (referencia/escenas.txt, second half)
"""
import collections, json, os, pathlib, struct, sys
try: import numpy as np
except ImportError:
    for p in sorted((pathlib.Path.home() / '.cache/codex-runtimes').glob('*/dependencies/python/bin/python3')):
        if sys.executable != str(p): os.execv(str(p), [str(p), *sys.argv])
    raise SystemExit('hace falta un Python con numpy')
AQUI = pathlib.Path(__file__).resolve().parent
RAIZ = next(p for p in AQUI.parents if (p / 'sw.iso').exists())
STAGE = RAIZ / 'datos/disco/Stage'
GUARDA = AQUI.parent / 'build/referencia/disco.json'


def lz(b):
    """LZ77 of the console, kinds 0x10 and 0x11."""
    n = b[1] | b[2] << 8 | b[3] << 16; i = 4; tipo = b[0]
    if not n: n, i = struct.unpack_from('<I', b, 4)[0], 8
    r = bytearray()
    while len(r) < n:
        f = b[i]; i += 1
        for k in range(7, -1, -1):
            if len(r) >= n: break
            if not f >> k & 1: r.append(b[i]); i += 1; continue
            a = b[i] >> 4
            if tipo == 0x10: c, v, i = a + 3, (b[i] & 15) << 8 | b[i + 1], i + 2
            elif a == 0: c, v, i = ((b[i] & 15) << 4 | b[i + 1] >> 4) + 0x11, (b[i + 1] & 15) << 8 | b[i + 2], i + 3
            elif a == 1: c, v, i = ((b[i] & 15) << 12 | b[i + 1] << 4 | b[i + 2] >> 4) + 0x111, (b[i + 2] & 15) << 8 | b[i + 3], i + 4
            else: c, v, i = a + 1, (b[i] & 15) << 8 | b[i + 1], i + 2
            p = len(r) - v - 1
            if v + 1 >= c: r += r[p:p + c]
            else:
                for q in range(c): r.append(r[p + q])
    return bytes(r[:n])


def u8(b):
    raiz = struct.unpack_from('>I', b, 4)[0]; n = struct.unpack_from('>I', b, raiz + 8)[0]; t = raiz + 12 * n; r, pila = {}, [('', n)]
    for i in range(1, n):
        a, o, s = struct.unpack_from('>3I', b, raiz + 12 * i); e = t + (a & 0xFFFFFF); nombre = b[e:b.index(0, e)].decode('cp932')
        while i >= pila[-1][1]: pila.pop()
        if a >> 24: pila.append((pila[-1][0] + nombre + '/', s))
        else: r[pila[-1][0] + nombre] = b[o:o + s]
    return r


def partes(b, en=0, n=None):
    """The sections of a .bzs (or of one of its layers): name, how many, where."""
    if n is None: n, en = struct.unpack_from('>H', b, 4)[0], struct.unpack_from('>I', b, 8)[0]
    for k in range(n):
        p = en + 12 * k; q, c, _, o = struct.unpack_from('>4sHHI', b, p); yield q.decode('latin1'), c, p + o if o else 0


def sala(b):
    r = dict(entradas=[], capas={}, saltos=[], capa_por=[])
    for q, c, o in partes(b):
        if q == 'PLY ':
            r['entradas'] = [struct.unpack_from('>H', b, o + 24 * k + 22)[0] for k in range(c)]; r['donde'] = [struct.unpack_from('>3f', b, o + 24 * k + 4) for k in range(c)]
        elif q == 'SCEN':
            for k in range(c):
                p = o + 0x28 * k; r['saltos'].append([b[p:p + 32].split(b'\0')[0].decode('latin1'), *b[p + 32:p + 36]])
        elif q == 'LYSE': r['capa_por'] = [list(struct.unpack_from('>hbB', b, o + 4 * k)) for k in range(c)]
        elif q == 'RMPL': r['juntas'] = [b[o + 4 * k] for k in range(c)]
        elif q == 'STIF': r['zona'] = [b[o + 14], struct.unpack_from('>b', b, o + 15)[0]]
        elif q == 'LAY ':
            for k in range(c):
                p = o + 8 * k; n, _, d = struct.unpack_from('>HHI', b, p)
                cosas = sum(m for x, m, _ in partes(b, p + d, n) if x not in ('OBJN', 'ARCN')) if n else 0
                if cosas: r['capas'][k] = cosas
    return r


def triangulos(b):
    """The faces of a KCL: their three corners, their normal and the number of their kind of ground (in the .plc)."""
    P, N, T, B = struct.unpack_from('>4I', b); T += 16; n = (B - T) // 16
    pos = np.frombuffer(b, '>f4', (N - P) // 12 * 3, P).reshape(-1, 3).astype(float); nor = np.frombuffer(b, '>f4', (T - N) // 12 * 3, N).reshape(-1, 3).astype(float)
    q = np.frombuffer(b, np.dtype([('h', '>f4'), ('i', '>u2', 6)]), n, T); i = q['i'].astype(int); h = q['h'].astype(float)
    ok = (i[:, 0] < len(pos)) & (i[:, 1:5].max(1) < len(nor)); i, h = i[ok], h[ok]; t = i[:, 5]; v, f, a, b2, c = pos[i[:, 0]], nor[i[:, 1]], nor[i[:, 2]], nor[i[:, 3]], nor[i[:, 4]]
    ca, cb = np.cross(a, f), np.cross(b2, f); da, db = (ca * c).sum(1), (cb * c).sum(1); ok = (abs(da) > 1e-6) & (abs(db) > 1e-6)
    v, f, ca, cb, da, db, h, t = (x[ok] for x in (v, f, ca, cb, da, db, h, t))
    return np.stack([v, v + cb * (h / db)[:, None], v + ca * (h / da)[:, None]], 1), f, t


def firme(V, N, T, plc):
    """The faces that hold Link (bit 24 of the first code of their kind lets him through), and of them the ones that do not swallow him nor
    burn (third digit of the second code)."""
    C = np.array([struct.unpack_from('>2I', plc, 8 + struct.unpack_from('>H', plc, 4)[0] * i) for i in range(struct.unpack_from('>H', plc, 6)[0])] if len(plc) >= 8 else [(0, 0)])
    C = C[np.minimum(T, len(C) - 1)]; k = (N[:, 1] > 0.8) & (C[:, 0] & 0x1000000 == 0); b = k & (C[:, 1] >> 16 & 15 == 0); b = b if b.any() else k
    return (V[k], N[k]), (V[b], N[b])


def suelo(S, x, y, z, sube=120, baja=400):
    """The height of the floor under a point, or None."""
    V, _ = S; a, b, c = V[:, 0], V[:, 1], V[:, 2]
    d = (b[:, 2] - c[:, 2]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 2] - c[:, 2]); d = np.where(abs(d) < 1e-9, 1e-9, d)
    u = ((b[:, 2] - c[:, 2]) * (x - c[:, 0]) + (c[:, 0] - b[:, 0]) * (z - c[:, 2])) / d; w = ((c[:, 2] - a[:, 2]) * (x - c[:, 0]) + (a[:, 0] - c[:, 0]) * (z - c[:, 2])) / d
    k = (u >= -1e-3) & (w >= -1e-3) & (u + w <= 1.001); h = u * a[:, 1] + w * b[:, 1] + (1 - u - w) * c[:, 1]; h = h[k & (h < y + sube) & (h > y - baja)]
    return float(h.max()) if len(h) else None


def sitio(S, muros, puertas):
    """Where to stand in a room that has no entrance, (x, y, z, turn): some steps in from one of its doors, so that the camera behind Link
    is in the room too; or in the clearest place of its main floor."""
    def libre(x, y, z):
        m = muros[(muros[:, 1] > y + 30) & (muros[:, 1] < y + 250)] if len(muros) else muros
        return float(np.hypot(m[:, 0] - x, m[:, 2] - z).min()) if len(m) else 1e9
    mejor = None
    for px, py, pz, g in puertas:
        for lado in (1, -1):
            s, c = np.sin(g * np.pi / 32768) * lado, np.cos(g * np.pi / 32768) * lado; y, llega = py, 0
            for r in range(100, 1300, 100):   # as far as the floor goes on without a step
                h = suelo(S, px + s * r, y, pz + c * r, 60, 60)
                if h is None: break
                y, llega = h, r
                if r in (500, 600, 700, 800, 900): donde = round(px + s * r), round(h + 1), round(pz + c * r), (g + (0 if lado == 1 else 32768)) % 65536
            if llega >= 600 and (mejor is None or llega > mejor[0]): mejor = llega, donde
    if mejor: return mejor[1]
    m = S[0].mean(1); area = np.linalg.norm(np.cross(S[0][:, 1] - S[0][:, 0], S[0][:, 2] - S[0][:, 0]), axis=1); alto = np.round(m[:, 1] / 50)
    cual = max(set(alto), key=lambda v: area[alto == v].sum()); k = abs(alto - cual) <= 1; m, area = m[k], area[k]; medio = (m * area[:, None]).sum(0) / area.sum()
    for x, y, z in [medio, *m[np.argsort(-area)][:400]]:
        h = suelo(S, x, y, z, 60, 60)
        if h is None: continue
        r = min(libre(x, h, z), 600) - 0.1 * np.hypot(x - medio[0], z - medio[2])
        if mejor is None or r > mejor[0]: mejor = r, x, h, z
    _, x, y, z = mejor; g = int(np.arctan2(medio[0] - x, medio[2] - z) * 32768 / np.pi) if np.hypot(medio[0] - x, medio[2] - z) > 200 else 0
    return round(x), round(y + 1), round(z), g % 65536


def puertas(b):
    r = []
    def mira(en, n):
        for q, c, o in partes(b, en, n):
            if q == 'DOOR': r.extend(struct.unpack_from('>3f', b, o + 36 * i + 8) + struct.unpack_from('>H', b, o + 36 * i + 22) for i in range(c))
            elif q == 'LAY ' and n is None:
                for k in range(c):
                    m, _, d = struct.unpack_from('>HHI', b, o + 8 * k)
                    if m: mira(o + 8 * k + d, m)
    mira(0, None); return r


def disco():
    if GUARDA.exists() and GUARDA.stat().st_mtime > pathlib.Path(__file__).stat().st_mtime: return json.loads(GUARDA.read_text())
    r = {}
    for c in sorted(STAGE.iterdir()):
        f = c / f'{c.name}_stg_l0.arc.LZ'
        if not f.exists(): continue
        a = u8(lz(f.read_bytes())); e = r[c.name] = dict(salas={}, capas=sorted(int(x.name.split('_l')[-1].split('.')[0]) for x in c.glob('*_stg_l*.arc.LZ')))
        e['escenario'] = sala(a['dat/stage.bzs']) if 'dat/stage.bzs' in a else {}
        for q, b in a.items():
            if q.startswith('rarc/') and q.endswith('.arc'):
                s = u8(lz(b) if b[:1] in b'\x10\x11' else b)
                if 'dat/room.bzs' not in s: continue
                x = sala(s['dat/room.bzs']); e['salas'][int(q.rsplit('_r', 1)[1].split('.')[0])] = x
                x['modelo'] = len(s.get('g3d/room.brres', b''))
                if 'kcl/room.kcl' not in s: continue
                V, N, T = triangulos(s['kcl/room.kcl']); S, F = firme(V, N, T, s.get('dat/room.plc', b'')); muros = V[abs(N[:, 1]) < 0.3].reshape(-1, 3)
                x['pisa'] = [bool(len(S[0]) and suelo(S, *p, 300, 1500) is not None) for p in x.get('donde', [])]
                if len(F[0]) and not any(ok and i < 255 for ok, i in zip(x['pisa'], x['entradas'])): x['sitio'] = sitio(F, muros, puertas(a['dat/stage.bzs']) if 'dat/stage.bzs' in a else [])
        e['salas'] = {str(k): v for k, v in sorted(e['salas'].items())}
    GUARDA.parent.mkdir(parents=True, exist_ok=True); GUARDA.write_text(json.dumps(r)); return r


def llegan(D):
    """(stage, room) -> how many times the game itself goes there with each layer, entrance and time of day."""
    r = collections.defaultdict(collections.Counter)
    for e in D.values():
        for s in [e['escenario'], *e['salas'].values()]:
            for n, sa, ca, en, no in s.get('saltos', []): r[n, sa][ca, en, no] += 1
    return r


# Seen in their pictures: where the most used entrance is a cutscene, a fall or a closed program. (stage, room): for the layers nobody jumps
# to; (stage, room, layer): for that one; '@': none is good
MEJOR = {('F000', 0): 7, ('F000', 0, 0): 7, ('F000', 0, 10): 7, ('D301', 1): 0, ('F404', 2): 0, ('F404', 2, 0): 0, ('F407', 0): 2, ('F400', 0, 5): 0, ('F100_1', 0): 1,
         ('F100_1', 0, 0): 1, ('F301_2', 0): '@', ('F300_1', 2): 0, ('F300_1', 2, 0): 0, ('F021', 0): 0}


def todas(D, fotos='60,150', escena='60,150,300,600'):
    """A scene for each room, layer and time of day. The entrance is the one the game uses most to go there; without one, the first of the room
    that has floor under it; and in the rooms that are only walked into, a place in front of a door (@x,y,z,turn)."""
    L, r, sin = llegan(D), [], []
    for n, e in D.items():
        por = e['escenario'].get('capa_por') or []; noches = any(x[1] == 1 for x in por)
        for k, s in e['salas'].items():
            usa = L[n, int(k)]; veces, escenas = collections.Counter(), collections.Counter(); pisa = s.get('pisa') or [True] * len(s['entradas'])
            hay = [x for x, p in zip(s['entradas'], pisa) if x < 255 and (p or any(en == x for _, en, _ in usa))]; lugar = ''
            if not hay or MEJOR.get((n, int(k))) == '@':
                if s.get('sitio'): hay, lugar = [0], ' @%d,%d,%d,%d' % tuple(s['sitio'])
                elif [x for x in s['entradas'] if x < 255]: hay = [x for x in s['entradas'] if x < 255]
                else: sin.append(f'{n} {k}'); continue
            for (c, en, no), v in usa.items():   # from layer 13 on they are cutscenes: their entrances only for want of others
                if en in hay: veces[en] += v if c > 12 else 1000 * v; escenas[en] += v
            general = MEJOR.get((n, int(k)), veces.most_common(1)[0][0] if veces else hay[0])
            capas = sorted({0} | {int(c) for c in s['capas']} | {c for c, _, _ in usa})
            for c in capas:
                suyas = collections.Counter({en: v for (c2, en, _), v in usa.items() if c2 == c and en in hay})
                en = 0 if general == '@' else suyas.most_common(1)[0][0] if suyas else escenas.most_common(1)[0][0] if c > 12 and escenas else general
                en = MEJOR.get((n, int(k), c), en)
                # layer 0 lets the game choose by the time of day; the others say in LYSE when they are used
                cuando = {0, 1} if c == 0 and noches else {x[1] for x in por if x[2] == c and x[1] in (0, 1)} or {0}
                for no in sorted(cuando): r.append((f"{n}-{k}-c{c}{'n' if no else ''}", n, int(k), c, en, no, (escena if c > 12 else fotos) + lugar, *(['# sala casi vacía en el disco'] if s.get('modelo', 0) < 10000 else [])))
    return r, sin


if __name__ == '__main__':
    D = disco(); que = sys.argv[1] if len(sys.argv) > 1 else ''
    if que == 'todas':
        r, sin = todas(D)
        for x in r: print(*x)
        print('# salas sin entrada propia (se llega andando desde otra):', ', '.join(sin), file=sys.stderr); print(len(r), 'escenas', file=sys.stderr)
        raise SystemExit
    if que == 'mira':
        L = llegan(D)
        for n, e in D.items():
            if sys.argv[2:] and n not in sys.argv[2:]: continue
            print(n, 'capas en el disco', e['capas'], 'capa según aventura', e['escenario'].get('capa_por'), 'zona', e['escenario'].get('zona'))
            for k, s in e['salas'].items():
                print('  sala', k, 'capas', {int(a): b for a, b in s['capas'].items()}, 'entradas', s['entradas'], 'llegan (capa, entrada, noche)', dict(L[n, int(k)]))
    else: print(__doc__)

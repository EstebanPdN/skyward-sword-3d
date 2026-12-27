#!/usr/bin/env python3
"""lee_volcado.py archivo.swv [-e juego.elf] [-m DIRECCION BYTES] [-t]: lo que la consola guardó con L+R+SELECT o al fallar.
Escribe al lado una carpeta con foto.png, registro.txt, actores.txt, pasos.csv y gpu-N.bin (tools/read_list.py), y un resumen en pantalla con nombres de funciones.
-m: ese trozo de memoria; -t: toda la memoria, en memoria/<dirección>.bin (tarda).
lee_volcado.py registro.txt [-e juego.elf]: el registro, con los nombres de las funciones en lugar de sus direcciones.
Sin -e busca el .elf cuya huella es la del programa que lo escribió."""
import bisect, collections, os, pathlib, re, struct, subprocess, sys, zlib
P = pathlib.Path(__file__).resolve().parent.parent
K = pathlib.Path(os.environ.get('DEVKITPRO') or pathlib.Path.home() / 'devkitpro') / 'devkitARM/bin'


def lz4(b, n):
    r = bytearray(); i = 0; fin = len(b)
    while i < fin:
        t = b[i]; i += 1; s = t >> 4
        if s == 15:
            while True:
                c = b[i]; i += 1; s += c
                if c != 255: break
        r += b[i:i + s]; i += s
        if i >= fin: break
        d = b[i] | b[i + 1] << 8; i += 2; m = (t & 15) + 4
        if m == 19:
            while True:
                c = b[i]; i += 1; m += c
                if c != 255: break
        p = len(r) - d
        if d >= m: r += r[p:p + m]
        else: r += (bytes(r[p:]) * (m // d + 1))[:m]
    assert len(r) == n, 'trozo roto'
    return bytes(r)


class Elf:
    def __init__(s, f):
        s.ruta = pathlib.Path(f); b = s.ruta.read_bytes(); po, = struct.unpack_from('<I', b, 28); n, = struct.unpack_from('<H', b, 44); s.trozos = []
        for i in range(n):
            t, o, v, _, fs, ms, fl, _ = struct.unpack_from('<8I', b, po + 32 * i)
            if t == 1: s.trozos.append((v, b[o:o + fs], fl))
        s.codigo = min(s.trozos)
    def huella(s):
        v, b, _ = s.codigo; n = (len(b) + 4095) & ~4095; b = b.ljust(n, b'\0'); h = 2166136261
        for o in range(0, n - 4096, 1024): h = (h ^ struct.unpack_from('<I', b, o)[0]) * 16777619 & 0xFFFFFFFF
        return h
    def nombres(s):
        t = subprocess.run([str(K / 'arm-none-eabi-nm'), '-C', '--defined-only', str(s.ruta)], capture_output=True, text=True).stdout; d = {}
        for l in t.splitlines():
            m = re.match(r'([0-9a-f]+) (\w) (.*)', l)
            if m and m[3][0] != '$': d.setdefault(int(m[1], 16) & ~1, m[3])
        s.dir = sorted(d); s.nom = d
    def quien(s, a, donde=True):
        i = bisect.bisect_right(s.dir, a) - 1
        if i < 0: return f'{a:08x}'
        n = s.nom[s.dir[i]]; n = re.sub(r'\(anonymous namespace\)::', '', n); n = n if len(n) < 90 else n[:87] + '...'
        return f'{n}+{a - s.dir[i]:x}' if donde and a != s.dir[i] else n
    def llamada(s, a):  # is there a call right before this address?
        v, b, _ = s.codigo; o = a - 4 - v
        if a & 3 or o < 0 or o + 4 > len(b): return False
        w, = struct.unpack_from('<I', b, o); return w & 0x0F000000 == 0x0B000000 or w & 0xFE000000 == 0xFA000000 or w & 0x0FFFFFF0 == 0x012FFF30 or w & 0x0FFFF000 == 0x0E1A0F00


def busca(huella, dado):
    if dado: e = Elf(dado); e.vale = huella is None or e.huella() == huella; return e
    L = [d / f for d in [P, *sorted(P.parent.glob('*')), P.parent.parent / 'port'] for f in ('build/consola/skyward.elf', 'build/juego/juego.elf', 'build/juego/juego_t.elf')]
    L = sorted({f.resolve() for f in L if f.exists()}, key=lambda f: (P not in f.parents, -f.stat().st_mtime))
    for f in L:
        try: e = Elf(f)
        except (struct.error, ValueError): continue  # somebody is linking it right now
        if huella is None or e.huella() == huella: e.vale = True; return e
    if not L: raise SystemExit('no hay ningún .elf; dalo con -e')
    e = Elf(L[0]); e.vale = False; return e


def png(ruta, an, al, rgb):
    filas = b''.join(b'\0' + rgb[y * an * 3:(y + 1) * an * 3] for y in range(al)); t = lambda n, d: struct.pack('>I', len(d)) + n + d + struct.pack('>I', zlib.crc32(n + d))
    ruta.write_bytes(b'\x89PNG\r\n\x1a\n' + t(b'IHDR', struct.pack('>2I5B', an, al, 8, 2, 0, 0, 0)) + t(b'IDAT', zlib.compress(filas, 6)) + t(b'IEND', b''))


def registro(ruta, elf):
    t = pathlib.Path(ruta).read_text(errors='replace'); m = re.search(r'huella ([0-9a-f]{8})', t); e = busca(int(m[1], 16) if m else None, elf); e.nombres()
    if not e.vale or not m: print(f'OJO: {e.ruta} puede no ser el programa que escribió esto')
    for l in t.splitlines():
        if re.match(r'(hilo |pila:|FALLO|ALTO|PARADO|r\d|sp )', l) or re.search(r'fallo de', l):
            print(re.sub(r'\b0*([0-9a-f]{6,8})\b', lambda q: '\n    ' + e.quien(int(q[1], 16)) if e.llamada(int(q[1], 16)) else q[0], l))
        else: print(l)


def listas(g, S):  # what stops the real GPU for good, and the emulator lets pass (tools/read_list.py)
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); from read_list import List
    o = k = 0; antes = {}
    while o + 8 <= len(g):
        p, w = struct.unpack_from('<2I', g, o); r = S / f'gpu-{k}.bin'; r.write_bytes(struct.pack('<2I', 0, w) + g[o + 8:o + 8 + 4 * w]); l = List(str(r)); l.reg.update(antes); n = l.run(); antes = l.reg
        print(f'lista de la GPU {k}: parte {p}, {w} palabras, {n} dibujos, {len(l.faults)} fallos' + ''.join(chr(10) + x for x in l.faults[:20])); o += 8 + 4 * w; k += 1


def main():
    a = sys.argv[1:]; op = {}
    while '-e' in a: i = a.index('-e'); op['e'] = a[i + 1]; del a[i:i + 2]
    if '-m' in a: i = a.index('-m'); op['m'] = int(a[i + 1], 16), int(a[i + 2], 0); del a[i:i + 3]
    todo = '-t' in a; a = [x for x in a if x != '-t']
    if not a: raise SystemExit(__doc__)
    f = pathlib.Path(a[0])
    if f.open('rb').read(8) != b'SWDUMP1\n': return registro(f, op.get('e'))
    b = f.read_bytes(); i = 8; partes = collections.defaultdict(list); mem = {}
    while i + 16 <= len(b):
        q, extra, largo, g = struct.unpack_from('<4s3I', b, i)
        if i + 16 + g > len(b): print('el archivo está cortado'); break
        (mem.__setitem__(extra, (i + 16, largo, g)) if q == b'MEMO' else partes[q.decode()].append((extra, i + 16, largo, g))); i += (16 + g + 3) & ~3
    def abre(o, largo, g): d = b[o:o + g]; return d if g == largo else d * (largo // 4) if g == 4 and largo >= 8 else lz4(d, largo)
    def parte(q): return b''.join(abre(*x[1:]) for x in partes[q])
    claves = sorted(mem); hechos = {}
    def lee(dirc, n):
        r = b''
        while n > 0:
            k = bisect.bisect_right(claves, dirc) - 1
            if k < 0 or dirc >= claves[k] + mem[claves[k]][1]: break
            c = claves[k]; hechos[c] = hechos.get(c) or abre(*mem[c]); t = hechos[c][dirc - c:dirc - c + n]; r += t; n -= len(t); dirc += len(t)
        return r
    if 'm' in op:
        d, n = op['m']; t = lee(d, n)
        for o in range(0, len(t), 16): print(f'{d + o:08x}  ' + ' '.join(f'{x:08x}' for x in struct.unpack(f'<{len(t[o:o + 16]) // 4}I', t[o:o + 16][:len(t[o:o + 16]) // 4 * 4])) + '  ' + ''.join(chr(c) if 32 <= c < 127 else '.' for c in t[o:o + 16]))
        return
    S = f.with_suffix(''); S.mkdir(exist_ok=True); info = parte('INFO').decode(errors='replace'); print(info.rstrip()); m = re.search(r'^huella ([0-9a-f]+)', info, re.M)
    if not mem: return listas(parte('GPU '), S)  # «60o» in a list of scenes: only this was kept
    e = busca(int(m[1], 16) if m else None, op.get('e')); e.nombres(); print(f"\nprograma: {e.ruta}" + ('' if e.vale else '   OJO: NO ES EL MISMO, los nombres no valen'))
    if partes['FOTO']:
        t = parte('FOTO'); r = bytearray(len(t))
        for y in range(240): l = t[(239 - y) * 1200:(240 - y) * 1200]; r[y * 1200:(y + 1) * 1200:3], r[y * 1200 + 1:(y + 1) * 1200:3], r[y * 1200 + 2:(y + 1) * 1200:3] = l[2::3], l[1::3], l[0::3]
        png(S / 'foto.png', 400, 240, bytes(r))
    (S / 'registro.txt').write_bytes(parte('LOG '))
    print('\nHILOS (de la llamada más honda a la primera)')
    for l in parte('HILO').decode().splitlines():
        n, func, pr, acabado, ajeno, baja, alta, sp, lr = l.split(); func, baja, alta, sp, lr = (int(x, 16) for x in (func, baja, alta, sp, lr))
        if acabado == '1': continue
        t = lee(sp & ~3 if sp else baja, alta - (sp & ~3 if sp else baja)); c = [w for w in struct.unpack(f'<{len(t) // 4}I', t[:len(t) // 4 * 4]) if e.llamada(w)]
        print(f"  {n}: {e.quien(func) if func else 'del dibujo'}, prioridad {pr}, {'espera' if sp else 'corría'}" + (f' en {e.quien(lr)}' if sp else f', pila {alta - baja} bytes'))
        c = c if sp else c[-24:]; print('     ' + ' < '.join(dict.fromkeys(e.quien(w, False) for w in c[:24])))
    A = []; act = parte('ACTO').decode(errors='replace').splitlines()
    for l in act: p = l.split(); vt = int(p[1], 16) - 8; A.append((e.nom.get(vt, '?').replace('vtable for ', ''), p))
    (S / 'actores.txt').write_text('clase\tdirección\tperfil\tnúmeros\tsala\tx\ty\tz\tgiro\n' + ''.join('\t'.join([c, p[0], p[2], p[4], *p[5:]]) + '\n' for c, p in sorted(A)))
    c = collections.Counter(c for c, _ in A); print(f"\nACTORES {len(A)}: " + ', '.join(f'{k} {v}' if v > 1 else k for k, v in c.most_common()))
    h = parte('HIST'); n = partes['HIST'][0][0] if partes['HIST'] else 0; u = len(h) // 512; H = [(*struct.unpack_from('<I4f2H', h, u * (k % 512)), *(struct.unpack_from('<f', h, u * (k % 512) + 24) if u > 24 else (0.,))) for k in range(max(0, n - 512), n)] # los volcados de antes, sin sonido
    (S / 'pasos.csv').write_text('paso;entero;logica;montaje;gpu;dibujos;triangulos;sonido\n' + ''.join(f'{x[0]};{x[1]:.2f};{x[2]:.2f};{x[3]:.2f};{x[4]:.2f};{x[5]};{x[6] * 4};{x[7]:.2f}\n' for x in H))
    if H: print(f'\nTIEMPOS de {len(H)} pasos (ms: media, 95 %, peor)'); [print(f'  {q:8}{sum(v) / len(v):7.1f}{v[int(len(v) * .95)]:7.1f}{v[-1]:7.1f}') for q, k in (('entero', 1), ('lógica', 2), ('montaje', 3), ('GPU', 4), ('sonido', 7)) for v in [sorted(x[k] for x in H)]]; print('  los más lentos: ' + ', '.join(f'{x[0]} ({x[2]:.0f} ms)' for x in sorted(H, key=lambda x: -x[2])[:6]))
    print(); listas(parte('GPU '), S)
    print(f"\nmemoria: {sum(x[1] for x in mem.values()) >> 20} MB en {len(mem)} trozos" + ('' if partes['FIN '] else '; FALTA EL FINAL') + f'\n{S}/')
    if todo:
        (S / 'memoria').mkdir(exist_ok=True); grupo = None
        for c in claves:
            if grupo is None or c != grupo[1]: grupo = [open(S / f'memoria/{c:08x}.bin', 'wb'), c]
            t = abre(*mem[c]); grupo[0].write(t); grupo[1] = c + len(t)


main()

#!/usr/bin/env python3
"""lamina.py out.png [-c columns] [-w width] a.png b.png ...: pictures side by side with their names."""
import pathlib, sys
try: from PIL import Image, ImageDraw
except ImportError:
    import os
    for p in sorted((pathlib.Path.home() / '.cache/codex-runtimes').glob('*/dependencies/python/bin/python3')):
        if sys.executable != str(p): os.execv(str(p), [str(p), *sys.argv])
    raise


def lamina(F, col=6, ancho=300):
    alto = ancho * 3 // 5; filas = (len(F) + col - 1) // col
    L = Image.new('RGB', (col * (ancho + 4), filas * (alto + 16)), (40, 40, 60)); d = ImageDraw.Draw(L)
    for i, f in enumerate(F):
        x, y = i % col * (ancho + 4), i // col * (alto + 16)
        L.paste(Image.open(f).convert('RGB').resize((ancho, alto), Image.BOX), (x, y + 13)); d.text((x + 2, y + 1), pathlib.Path(f).stem, fill=(255, 255, 0))
    return L


if __name__ == '__main__':
    a = sys.argv[1:]; o = {'-c': 6, '-w': 300}
    for k in o:
        if k in a: i = a.index(k); o[k] = int(a[i + 1]); del a[i:i + 2]
    if len(a) < 2: raise SystemExit(__doc__)
    lamina(a[1:], o['-c'], o['-w']).save(a[0])

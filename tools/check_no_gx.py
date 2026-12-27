#!/usr/bin/env python3
"""Regla número uno: en la consola nada traduce ni llama a GX.

check_no_gx.py [parte...]            cuenta las llamadas que quedan en lo que de verdad se compila (nativo/, gen/ y ss/), por carpeta;
                                     con partes de ruta, solo lo que las lleve (modelos: nw4r/g3d m/m3d)
check_no_gx.py --estricto [parte...] lo mismo, y falla si queda algo
check_no_gx.py --elf ARCHIVO NM      falla si el programa terminado lleva una función GX o GD
"""
import pathlib
import re
import subprocess
import sys

RAIZ = pathlib.Path(__file__).resolve().parents[1]
SS = (RAIZ.parent if (RAIZ.parent / "ss").is_dir() else RAIZ.parent.parent) / "ss"
CARPETAS = "c d egg f m nw4r s toBeSorted REL JSystem".split()
LLAMADA = re.compile(r"(?<![\w.:>])(?:GX|GD)[A-Z]\w*\s*\(")  # Sin los métodos de nw4r que llevan esos nombres
SIMBOLO = re.compile(r"\b[tTwW]\s+(?:_Z\d+)?((?:GX|GD)[A-Z]\w*)")
COMENTARIO = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
CADENA = re.compile(r'"(?:\\.|[^"\\\n])*"')
DECLARADA = re.compile(r"^\s*(?:extern|static|inline|void|bool|u8|u16|u32|f32)\b[^=;{]*\b(?:GX|GD)[A-Z]\w*\s*\([^;{]*\)\s*(?:;|\{)", re.M)


def fuentes():
    """Cada archivo del juego, del primer sitio que lo tenga: el nuestro, el corregido por gekko.py o el original."""
    nativo, gen = RAIZ / "juego/nativo/src", RAIZ / "build/juego/gen/src"
    vistos = {}
    for sitio in (nativo, gen, SS / "src"):
        for carpeta in CARPETAS if sitio != nativo else ["."]:
            for f in (sitio / carpeta).rglob("*.cpp"):
                vistos.setdefault(f.relative_to(sitio), f)
    return sorted(vistos.items())


def main():
    if "--elf" in sys.argv:
        en = sys.argv.index("--elf")
        elf, nm = sys.argv[en + 1], sys.argv[en + 2]
        hay = sorted(set(SIMBOLO.findall(subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout)))
        for nombre in hay:
            print("función GX en el programa:", nombre)
        print("regla número uno:", "ROTA" if hay else "cumplida", f"({len(hay)} funciones)")
        return bool(hay)
    partes = [a for a in sys.argv[1:] if not a.startswith("--")]
    carpetas, archivos, total = {}, 0, 0
    for ruta, f in fuentes():
        if partes and not any(p in str(ruta) for p in partes):
            continue
        texto = CADENA.sub('""', COMENTARIO.sub("", f.read_text(errors="replace")))
        n = len(LLAMADA.findall(DECLARADA.sub("", texto)))
        if n:
            archivos, total = archivos + 1, total + n
            carpetas.setdefault("/".join(ruta.parts[:2]), []).append((n, ruta.name))
    for carpeta, cuales in sorted(carpetas.items(), key=lambda i: -sum(n for n, _ in i[1])):
        mas = ", ".join(f"{nombre} {n}" for n, nombre in sorted(cuales, reverse=True)[:8])
        print(f"{sum(n for n, _ in cuales):6} llamadas en {len(cuales):3} archivos  {carpeta}: {mas}")
    print(f"{total:6} llamadas en {archivos:3} archivos por escribir")
    return bool(total) and "--estricto" in sys.argv


sys.exit(main())

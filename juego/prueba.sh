#!/bin/zsh
set -o pipefail
# prueba.sh: compila lo cambiado con rastro y enlaza juego_t.3dsx (se abre desde Atlas; luego rastro.py)
cd "$(dirname "$0")" && P=../../herramientas/venv/bin/python
$P objetos.py -j8 -t | head -1 && $P enlaza.py -r -t

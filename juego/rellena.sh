#!/bin/zsh
# rellena.sh [-t]: busca de cero lo que falta por enlazar, escribe build/juego/relleno y enlaza hasta que no falte nada
cd "$(dirname "$0")"; P=../../herramientas/venv/bin/python
$P enlaza.py $1 && : > ../build/juego/faltan_relleno.txt && $P datos.py $1 | tail -1
for i in 1 2 3 4; do $P enlaza.py -r $1; [[ -s ../build/juego/faltan_relleno.txt ]] || break; $P datos.py -a $1 | tail -1; done

#!/bin/zsh
# cia.sh [--final | --prueba lista.txt [apartado]]: hace un CIA con el juego ya compilado (objetos.py, rellena.sh), y no lo hace si algo no compila o falta
# por enlazar. --final es el de jugar: build/consola/skyward_final.cia, título 0xD0521. Los otros, build/consola/skyward.cia.
# Sin --final es la versión de prueba: otro título (0xF7E52) y dentro la parte de forge.test, que solo hace algo cuando la
# abre forge.test; si no, arranca igual y sin red. --prueba: lleva dentro ese recorrido, o
# solo un apartado suyo («# == corta»); vale cuando no hay prueba.txt en la tarjeta.
[[ $1 == --prueba ]] && set -- $1 ${2:A} $3; cd "$(dirname "$0")" || exit 1; P=../../herramientas/venv/bin/python; D=${DEVKITPRO:-$HOME/devkitpro}; O=../build/consola; J=../build/juego; mkdir -p $O
$P enlaza.py -r || exit 1
if [[ $1 == --final ]]; then python3 ../consola/paquete.py $J/juego.elf $O/skyward_final.cia --final; exit; fi
F=$PWD; while [[ ! -d "$F/TOOLS/FORGE STORE" && $F != / ]]; do F=${F:h}; done; F="$F/TOOLS/FORGE STORE/tools/forge-test/device" # igual desde port/ que desde una rama
A=(-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft); L=()
# SW_LISTA_INTERNA=1: usa la lista compilada incluso si existe prueba.txt en la SD.
simbolo=""
[[ ${SW_LISTA_INTERNA:-0} == 1 ]] && simbolo=".global swListaFija\nswListaFija:"
if [[ $1 == --prueba ]]; then L=($O/lista.o); awk -v q="$3" '/^# == /{p=$3==q} (p||q=="")&&!/^#/&&NF' "$2" > $O/lista.txt; [[ -s $O/lista.txt ]] || { echo "nada que recorrer"; exit 1; }; print ".section .rodata\n${simbolo}\n.global swListaDentro\nswListaDentro: .incbin \"${O:A}/lista.txt\"\n.byte 0" | $D/devkitARM/bin/arm-none-eabi-gcc $A -c -x assembler - -o $L || exit 1; fi
$D/devkitARM/bin/arm-none-eabi-gcc $A -mword-relocations -D__3DS__ -O2 -ffunction-sections -w -I"$D/libctru/include" -I"$F" -c ../consola/forja.c -o $O/forja.o &&
$D/devkitARM/bin/arm-none-eabi-g++ $A -specs=3dsx.specs -Wl,--no-wchar-size-warning,--no-enum-size-warning,-z,muldefs,--no-warn-rwx-segments -Wl,--section-ordering-file=orden.ld $O/forja.o $L @$J/lista.rsp -L$D/libctru/lib -L$D/portlibs/3ds/lib -lz -lctru -lm -o $O/skyward.elf &&
python3 ../consola/paquete.py $O/skyward.elf $O/skyward.cia

#!/bin/zsh
# Compila la prueba de la capa de sistema para la 3DS: ../build/juego/sistema.3dsx (para el emulador)
set -e; cd "${0:a:h}/.."; D=${DEVKITPRO:-$HOME/devkitpro}; G=$D/devkitARM/bin/arm-none-eabi-g++; B=../build/juego/sistema; mkdir -p $B
F=(${=$(python3 -c "import re;print(' '.join(x for x in re.search(r\"^F='(.*)'\\.split\",open('sondeo.py').read(),re.M)[1].split() if x not in('-fsyntax-only','-fmax-errors=60')))")})
for f in sistema/mem sistema/os sistema/mtx sistema/disco sistema/video sistema/mando pruebas/sistema; do $G $F -O2 -c -include compat.h -I include -I ../build/juego/gen/include -I ../../ss/include $f.cpp -o $B/${f:t}_${f:h}.o 2> $B/err_${f:t}.txt || { grep -m8 error $B/err_${f:t}.txt; exit 1; } & done; wait
A=(-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft); for f in sistema/nucleo pruebas/sistema_main; do $G $A -O2 -Wall -D__3DS__ -I $D/libctru/include -c $f.cpp -o $B/${f:t}.o; done
$G $A -specs=3dsx.specs -Wl,--no-warn-rwx-segments $B/*.o -L $D/libctru/lib -lctru -lm -o $B/sistema.elf && $D/tools/bin/smdhtool --create "Prueba de sistema" "Hilos, memoria, disco, video y mando" "local" $D/libctru/default_icon.png $B/sistema.smdh && $D/tools/bin/3dsxtool $B/sistema.elf ../build/juego/sistema.3dsx --smdh=$B/sistema.smdh --romfs=../build/juego/romfs && ls -la ../build/juego/sistema.3dsx

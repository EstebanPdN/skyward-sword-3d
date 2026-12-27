#!/bin/zsh
# aspectos.sh: junta los aspectos que anotó juego_t, los prepara en el Mac y deja aspectos.bin en la tarjeta del emulador
cd "$(dirname "$0")"; D=$(ls -d ~/.atlas/azahar/*/system/Azahar/sdmc/3ds/skyward | head -1); A=../aspectos; mkdir -p $A
[[ -s $D/aspectos_nuevos.txt ]] && { cat $D/aspectos_nuevos.txt >> $A/registros.txt; rm $D/aspectos_nuevos.txt; sort -u $A/registros.txt -o $A/registros.txt; }
O=../build/aspectos_mac; [[ $O -nt gpu/material.hpp && $O -nt mac/aspectos_mac.cpp && $O -nt ../convert/src/look.cpp ]] || clang++ -O2 -std=c++20 -Wl,-dead_strip,-undefined,dynamic_lookup -I../render/include mac/aspectos_mac.cpp ../convert/src/look.cpp ../convert/src/look_check.cpp -o $O || exit 1
$O $A/aspectos.bin $A/registros.txt && cp $A/aspectos.bin $D/

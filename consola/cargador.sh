#!/bin/zsh
# cargador.sh: compila el cargador de datos -> build/consola/cargador.cia
cd "$(dirname "$0")"; D=${DEVKITPRO:-$HOME/devkitpro}; O=../build/consola; mkdir -p $O
F=$PWD; while [[ ! -d "$F/TOOLS/FORGE STORE" && $F != / ]]; do F=${F:h}; done; F="$F/TOOLS/FORGE STORE/tools/forge-test/device" # igual desde port/ que desde una rama
A=(-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations -D__3DS__ -O2 -g -ffunction-sections -w -I"$D/libctru/include" -I"$D/portlibs/3ds/include" -I"$F")
IP=$(ipconfig getifaddr en0)
$D/devkitARM/bin/arm-none-eabi-gcc $A -c forja.c -o $O/forja.o && $D/devkitARM/bin/arm-none-eabi-g++ $A -std=gnu++20 -fno-exceptions -fno-rtti -DSW_MAC=\"$IP\" -c cargador/main.cpp -o $O/cargador.o &&
$D/devkitARM/bin/arm-none-eabi-g++ $A -specs=3dsx.specs -Wl,--gc-sections -Wl,--no-warn-rwx-segments -Wl,--no-enum-size-warning $O/cargador.o $O/forja.o -L$D/libctru/lib -L$D/portlibs/3ds/lib -lz -lctru -lm -o $O/cargador.elf && python3 paquete.py $O/cargador.elf $O/cargador.cia

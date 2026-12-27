# El juego en la 3DS: cómo se compila y se prueba

Lee antes `../ARQUITECTURA.md`. Python: `../../herramientas/venv/bin/python` (aquí, `$P`). Todo se lanza desde `juego/` de tu rama.

## Compilar
- `$P objetos.py -j4 [filtro]`: compila lo cambiado del juego (`ss/` + parches de `gekko.py` + `nativo/`). Entero, 70 s con 13 hilos.
- `./rellena.sh`: enlaza y busca de cero lo que falta (lo que no está decompilado se rellena con `sw_falta`, que lo dice en el registro).
  Después basta `$P enlaza.py -r` → `../build/juego/juego.3dsx`.
- `$P sondeo.py [filtro] -j4`: solo la sintaxis, con los errores juntos por causa.
- Con rastro: `./prueba.sh` → `juego_t.3dsx`. Anota cada función nueva y, cada segundo, dónde está cada hilo. Es lento; solo para buscar fallos.

## Datos y dependencias

La carpeta de este repositorio se llama `port` en el entorno de desarrollo. A su lado se sitúan `ss` y `herramientas/venv`. Las herramientas de compilación usan Python 3, zsh y devkitPro en `~/devkitpro`. Se necesitan los archivos de configuración SOUE01, las cabeceras generadas en `ss/build/SOUE01/include` y `ss/orig/SOUE01/sys/main.dol` del disco propio. Los cambios locales del árbol del juego son necesarios para reproducir el enlace actual.

Desde la raíz del port, `python3 convertidor/rehaz.py -d /ruta/al/disco-extraido` procesa los datos para la tarjeta en macOS. Coloca el contenedor resultante como `/3ds/Skyward/data.skyward` y los aspectos de la misma versión como `/3ds/Skyward/aspectos.bin`. Los archivos de sonido del sistema y las partidas son locales.

## Pruebas

En el directorio `juego`, ejecuta la prueba del detector sin datos del disco.

```sh
exe=$(mktemp)
clang++ -std=c++17 pruebas/gesto.cpp -o "$exe" && "$exe"
rm -f "$exe"
```

La compilación normal de juego arranca con la introducción. Los guiones `teclas.txt`, `escena.txt` y `prueba.txt` se reservan para pruebas explícitas. El arranque con rastro usa `prueba.sh`. En el CIA final se puede iniciar un recorrido manualmente desde PRUEBA si hay un archivo `escenas.txt`.

## Piezas
- `gekko.py`: traduce a C el ensamblador de la Wii (73 trozos) y aplica unos pocos parches de texto (`PARCHES`). Escribe en `../build/juego/gen`.
- `compat.h`, `include/`: lo que le falta a devkitARM respecto al compilador de la Wii.
- `sistema/`: hilos, memoria, disco, mando, sonido, partidas. `nucleo*.cpp` es lo único que usa libctru.
- `sistema/gx.cpp`, `gpu/`: lector de órdenes GX. **Provisional**: desaparece al acabar `nativo/`.
- `nativo/`: archivos del juego reescritos para dibujar con `render::`.
- `pruebas/`: se compilan y ejecutan en el Mac; la orden está al principio de cada una.

# Port de Skyward Sword a New Nintendo 3DS: arquitectura

El objetivo es que el juego decompilado (`ss/`) corra en una New 3DS a 60 FPS con al menos el 40 % libre, se vea igual que el original y
se pueda retirar GX por completo, incluidas las funciones, las listas de órdenes y los registros traducidos en la consola. Todo lo que dibuja
llama a `render::` (`port/render/include/render/render.hpp`), que escribe órdenes del PICA200. Lo que venga del disco en
formato de Wii se convierte antes en el Mac.

## Qué manda sobre qué
Un archivo del juego se busca en este orden: `port/juego/nativo/<ruta>` → `port/build/juego/gen/<ruta>` (parches de
`gekko.py`) → `ss/<ruta>`. Vale para `src/…​.cpp` y para `include/…​.h`. `ss/` es la decompilación exacta y **no se toca**.
Para sustituir un archivo se copia a `nativo/` con la misma ruta y se reescribe lo que dibuja; el resto se deja igual, para
que el juego se comporte como el original. Los `.cpp` de `nativo/` que no existen en `ss/` también se compilan.
Todo el juego se compila como `gnu++20`, así que puede incluir `render/render.hpp` y `render/hand.hpp` directamente.
Mientras quede algo por sustituir, `sistema/gx.cpp` y `gpu/` siguen leyendo las órdenes que falten: las dos vías llegan al
mismo `render::` en orden, así que se cambia archivo por archivo con el juego siempre en marcha. Al final se borran las dos
y `Tools/checks/check_no_gx.py` (Wind Waker) tiene que pasar.

## Referencias (leer y copiar; no editar)
- `../WIND WAKER/`: el port hermano, ya nativo y medido en consola. Lee primero `Documentation/technical/renderer.md` y
  `Documentation/explained/`. Motor en `Source/render`, juego nativo en `Source/port/src` y `Source/game`, consola en
  `Source/platforms/3ds`, conversores en `Tools/convert/src`.
- `../DUSKLIGHT/`: Twilight Princess. De aquí salen los volcados (`Source/platforms/3ds/runtime/application_dump*`,
  `dump_io*`, `durable_file*`, `dev_console.cpp`, `Docs/DIAGNOSTICS.md`).

## Reglas del PICA aprendidas en consola
- Las imágenes empiezan en múltiplos de 128 bytes; una lista de órdenes mide un múltiplo de 16 bytes.
- Los atributos fijos se mandan otra vez cuando cambia el formato de vértice; el relleno de un vértice nunca va primero.
- Las texturas de 4 bits no se copian a la VRAM. La memoria que lee la GPU es lineal; los montones del juego lo son.
- Nada de `osGetMemRegionFree`. Pocas escrituras grandes a la tarjeta. Cada hilo que espera tiene su propio aviso.
- La lógica dispone de 33,33 ms por paso y la presentación de 16,67 ms por imagen.
  El 40 % de margen deja 20 ms para la lógica y 10 ms para cada imagen. Comprueba la cadencia y los picos en la consola.
- Un puntero dado a `render::` tiene que seguir igual hasta que el paso se dibuje: lo que cambia cada paso va en `render::keep`.
- `render::beginStep` recibe una o dos imágenes por paso. Con dos, la primera usa la cámara y las poses
  intermedias y la segunda usa el estado completo. La simulación se ejecuta una sola vez. El motor evita
  interpolar al detectar cortes, sustituciones del modelo o cambios bruscos de posición.

## Formatos comunes (acordados; no cambiarlos sin avisar al coordinador)
- **`GXTexObj` (32 bytes) es un `native::Image`** (32 bytes): mismos sitios en las estructuras del juego, pero dentro va el
  registro del motor; `data` cuenta desde el propio registro, así que se copia con `port::imagen::pon`. Declarado en
  `nativo/include/port/imagen.hpp` (dueño: P4). Ahí están también repetición, filtros y comparación de tamaños.
- **TEX0**: la cabecera sigue como en el disco (bytes de la 3DS); `toTexData` lleva a un `native::Image` seguido de los
  píxeles del PICA en un múltiplo de 128. **TPL** y **fuentes**: lo mismo por cada imagen u hoja (dueño: P5).
- **Materiales BRRES**: las zonas de listas de dibujo se aprovechan para los datos nativos, del mismo tamaño o menor:
  `ResPixDL` (32) → `native::PixelState` y lo que el juego consulta; `ResTevColorDL` (128) → colores C0–C2 en s16 y K0–K3 en
  bytes; `ResTevData` (0x1E0) → `native::Look`; `ResShpData` → `native::Shape` y su malla. Las funciones `ResMat*::GXSet…/GXGet…`
  se quedan con su nombre (son métodos del juego) pero leen y escriben esos datos (dueño: P4).
- **Contenedor de datos** (`empaqueta.py`, `sistema/disco.cpp`): `sdmc:/3ds/Skyward/data.skyward` y, encima, `cambios.skyward`
  si existe (mismo formato; manda en los nombres repetidos). Así se prueba un archivo nuevo sin rehacer los 2 GB.

- **Lista de escenas** (`referencia/escenas.txt`, dueño P2): la leen el original en el Mac y el recorrido de la consola (P1), para que las
  fotos se puedan comparar una a una. Una escena por línea, `#` para comentarios:
  `id escenario sala capa entrada noche fotos [paso:botones:pasos …]`. `noche` 0/1; `fotos` son pasos separados por comas (`30,120`);
  los botones van en hexadecimal como en `teclas.txt`. El paso 0 es la primera vez que se ejecuta `dScStage_c` en esa escena, ya cargada.

## Quién hace qué
| Id | Parte | Archivos suyos |
|---|---|---|
| P1 | Sistema de la consola: arranque, memoria, hilos, terminal, registro, fallos, volcados L+R+Select, planes de prueba y recorrido | `juego/sistema/*` menos `gx.cpp`, `ax.cpp`, `nucleo_sonido.cpp`; `consola/*` |
| P2 | Referencia del original en el Mac y comparador | `referencia/*` |
| P3 | Convertidor 2.4 con todos los ports | `convertidor/*` |
| P4 | Modelos: nw4r::g3d, m3d, cámara, luces, niebla, motor, BRRES | `render/*`, `convert/*`, `juego/datos/brres.py`, `nativo/**/nw4r/g3d/**`, `m/m3d/*` (menos m_shadow, m_bline), `egg/gfx/` G3DUtility, IScnProc, ModelEx, AnalizeDL, Camera, Screen, StateGX, Frustum, Fog*, Light(Manager,Object) |
| P5 | 2D: nw4r::lyt, ut (letras), m2d, menús, textos, fundidos, vídeos THP | `nativo/**/nw4r/lyt/**`, `nw4r/ut/**`, `m/m2d.cpp`, `d/lyt/**`, `d_textbox`, `d_tag_processor`, `m_color_fader`, `eggColorFader`, `juego/datos/pantallas*`, vídeo |
| P6 | Efectos: partículas JPA, sombras, líneas, efectos de pantalla EGG, mapas de luz, agua, tiempo, dibujo propio de actores | `nativo/**/JSystem/JParticle/**`, `d_emitter`, `m_shadow`, `m_bline`, `d_shadow`, el resto de `egg/gfx`, `egg/core` Display/Video/Xfb, `d/tg/*`, `toBeSorted/*`, actores que llaman a GX, `juego/datos/particulas*` |
| D1–D3 | Decompilar lo que falta entero | su copia de `ss/` en `trabajo/dN` |

## Cómo se trabaja
- Cada P trabaja en su copia: `ramas/<id>/` es un clon entero de `port/` (`herramientas/ramas.py crea p4`). Los programas (`objetos.py`,
  `rellena.sh`, `enlaza.py`…) funcionan igual dentro de ella. Solo se editan los archivos propios de la tabla; si hace falta tocar
  otro, se apunta en la entrega. El coordinador junta con `herramientas/ramas.py une p4`; lo que ya entregaron
  los demás se trae a la rama con `herramientas/ramas.py trae p4` (hazlo cada vez que avise, y antes de entregar).
- Como mucho 4 compilaciones a la vez por agente (`objetos.py -j4`). Órdenes de menos de un minuto.
- **Emulador**: hay uno solo para todos. `herramientas/turno.sh coge <id>` antes y `suelta <id>` después; menos de 3 minutos por
  turno. Solo las herramientas `azahar_*` de Atlas. El emulador vale para ver, no para medir velocidad.
- **Consola**: solo la usa el coordinador. Nadie más llama a `forge-test`.
- No se inventa: si algo no se sabe, se mira en el código del juego. Nada de datos del juego dentro del código.
- Se borra lo que sobre (copias, capturas, compilaciones) al acabar. Entrega: `ramas/<id>.md`, corta: qué funciona **comprobado**,
  qué no, qué falta, y archivos ajenos tocados.

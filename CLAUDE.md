# The Aquatic Adventure of the Last Human → PS Vita (port en pruebas)

Hablar en español. Leer primero `docs/ROADMAP.md`; medidas en `VIABILIDAD_AQUATIC.md`.

- Fase actual: la que marca `docs/ROADMAP.md`. Actualizarlo al cerrar cada tarea.
- Este proyecto vive solo en esta carpeta. Los demás proyectos solo se leen.
- Base común: `../_VitaComun/conocimiento/00_INDICE.md` (empezar por `01_ARRANQUE_DE_PROYECTO.md`); ahí solo se añade.
- Solo la copia legal del usuario. Nada del juego ni derivado (decompilado, traducido, texturas) en git: todo en `work/`.
- Pedir permiso antes de descargar (nombre, origen, tamaño), de usar la Vita, de hacer commit y de subir a GitHub.
- Objetivo: 60 fps y juego completo 1:1. Nunca decir "funciona" sin haberlo visto en la Vita.
- No borrar nada sin preguntar. No tocar `ur0:tai/config.txt`. Los relojes los sube el usuario.
- Sin IP, correo ni datos personales en ningún fichero. Antes de subir algo: revisión de privacidad de `_VitaComun/guias/ESTRUCTURA_REPOS.md` (sección 6).

## Vita
- Solo con `~/wsl-agent-momodora63.sh` (en WSL; la consola de Aquatic, antes con `momodora41`; indicado por el usuario el 15-12). Nunca otra consola.
- Antes de usarla: `app running` debe dar `"entries":[]`. Avisar al usuario de que no abra juegos y decirle cuándo queda libre.
- `work/pasada.sh ETIQUETA SEGUNDOS instalar|eboot|no archivo:nombre...` (desde WSL): sube, abre, captura, cierra y baja el registro a `work/vita/ETIQUETA`. No editarlo durante una pasada.
- Al terminar las pruebas, renombrar en `ux0:data/aquatic/save` los ficheros de prueba (warp.txt, jefes.txt, nodrawskip, perfverbose, savedata.ini de prueba). Nunca pisar una partida del usuario.
- `save/luzentera` (vacío): capa de luces a tamaño completo, por si vuelve el error de GPU.

## Traducción
- Textos en `work/lang/textos.py`; `python work/lang/generar.py` (desde la raíz) crea `es.txt` y `es_draw.txt`. Van en el VPK personal (`app0:lang`) o en `ux0:data/aquatic/lang`, nunca en git.

## Compilar
- Vita: PATH con `/c/msys64/ucrt64/bin:/c/vitasdk/bin` y `VITASDK=C:/vitasdk`; `cmake --build build/vita -j8`. PC: `cmake --build build/pc -j8`.
- Tras mover la carpeta: `build/pc` y `build/vita` guardan la ruta antigua; borrar solo esas dos y configurar de nuevo (`cmake -S motor -B build/vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=C:/vitasdk/share/vita.toolchain.cmake`). No borrar `build/aot_gen`, `build/paq` ni los VPK.
- Si `_VitaComun` ya no queda al lado, corregir su ruta aquí.

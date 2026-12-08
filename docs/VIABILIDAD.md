# Estudio previo (07-12-2026)

> Escrito antes de las pruebas en la consola. Lo vigente está en [VIABILIDAD_AQUATIC.md](../VIABILIDAD_AQUATIC.md).

Leyenda: ✅ visto en la consola · 🖥️ leído en los archivos · 🌐 dato público · ⚠️ estimación. Nada probado aún en nuestra Vita.

## Veredicto: **viable con condiciones**, con runner propio
Lleva bytecode (VM): se aprovecha un runner propio ya existente sin traducir binarios. Los 60 fps no están demostrados; el riesgo está
en el dibujo, los efectos y la memoria de texturas, y se comprueba con una prueba corta antes de comprometerse.

## Copia analizada 🖥️
Steam App 401360, buildid 1379671. Exe SHA-256 `58cbbe78412320374c8a9135806378c1f429ea1166398b8b44549cdd14d66c07`.
Es un autoextraíble CAB estándar (`7z x` lo abre sin ejecutarlo); sin sección `.bind` (SteamStub). Dentro: `data.win`, OGG, el runner y `steam_api.dll`.

## Cifras 🖥️
| Dato | Valor | Lectura |
|---|---|---|
| Motor | GMS 1.4.1757 (GEN8 dice 1.0.0.1757), **bytecode 15, VM** | Lo mejor que podía salir |
| Código | 2341 entradas, 651 KiB; 13 scripts | Pequeño |
| Funciones | 188 nombres (10 son scripts del juego); **49 integradas no aparecen en el runner propio** | Muchas son triviales o alias; las serias: emisores de partículas, `mp_potential_step`, `effect_create_above`, `instance_activate_region` |
| Extensiones | 0; Steam solo para logros, estadísticas y marcadores | Sustitutos |
| Shaders | 6: onda, desenfoque gaussiano (2), desenfoque radial, aberración cromática y otro | Los de pantalla completa son caros en la GPU |
| Vista | 960×540 → 1920×1080, 60 pasos/s, 71 salas | Casi exacta en la Vita (960×544) |
| Texturas | 57 páginas, 822 MiB en RGBA, ~206 en DXT5 | Hay que comprimir |
| Texturas por sala | Media 76 MiB en DXT5, **máximo 112** (páginas enteras, sin lo que se crea jugando) | En el límite (112): reempaquetar por zona |
| Instancias colocadas | Media 386, máx. 1430 (`room_lobster`), 968 de ellas `obj_block` | Parecen paredes; baratas si se saltan |
| Tiles | Máx. 2397 por sala | Se recortan a la vista |
| Audio | 257 sonidos incrustados (75 MiB) + OGG | Convertir y leer en flujo |

## YoYo Loader 🌐
[Ficha 395](https://github.com/Rinnegatamante/YoYo-Loader-Vita-Compatibility/issues/395), mayo de 2022, versión 0.1 del cargador, donante Skilly Shooterstars:
«Ingame (high)», **~20 fps en casi todas las zonas y tirones frecuentes**; comprimir las texturas apenas ayudó. No hay informes posteriores.

## Rutas
| Ruta | A favor | En contra |
|---|---|---|
| **A. Runner propio (recomendada)** | Control total; camino ya probado | Adaptar conversor e intérprete de bytecode 13 a 15, ~49 funciones, texturas y efectos |
| B. YoYo Loader actual | Se prueba en una tarde | Pieza ajena, ~20 fps en 2022 |

## Riesgos
| Riesgo | Cómo se comprueba |
|---|---|
| GPU: efectos de pantalla completa [GPU-bound] | Medir una sala con y sin cada shader; hacerlos a media resolución si hace falta |
| CPU: partículas y cientos de objetos [CPU-bound] | Medir `room_lobster` en la Vita; pasar el bytecode a C++ (AOT) |
| VRAM [VMEM-bound] | Contar lo residente por sala tras reempaquetar |
| Fidelidad | Huellas contra el original |

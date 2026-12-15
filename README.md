# The Aquatic Adventure of the Last Human PSVITA

**ULTRA IA VIBECODED!**

[Español](#español) · [English](#english)

## Español

Port no oficial de *The Aquatic Adventure of the Last Human* para PS Vita. No es un emulador: es un motor propio que lee los datos del juego original y los ejecuta en la consola. Los datos salen de **tu propia copia** de Steam, que se convierte en tu PC.

**Versión 1.0.0** · Title ID `AQUA00002` · Estado: se juega en la Vita y casi todo va a 60 fps, pero todavía no se ha completado a mano de principio a fin. Descarga: [release v1.0.0](https://github.com/Botarguirix/TAAOTLHVita/releases/latest).

### 🤖 Proyecto 100 % "vibecoded"

Todo (código, herramientas, pruebas y documentación) lo ha escrito una IA. El usuario dirige, prueba en una PS Vita real y da feedback. Puede haber errores que nadie ha revisado a mano.

| Modelo de IA | Uso |
|---|---|
| **Claude Opus 5.5** (Anthropic) | Todo: motor, convertidor, rendimiento, depuración en la Vita y documentación |

Herramienta: Claude Code.

### ⚠️ Aviso legal

- **Este proyecto no apoya ni facilita la piratería.** Hace falta tu propia copia legal del juego en Steam. No pidas ni compartas archivos del juego.
- Este repositorio **no incluye el juego**: ni código, gráficos, música ni textos. Tampoco el código traducido ni los atajos de la versión personal. Lo que genera el convertidor sale del juego y es solo para ti.
- *The Aquatic Adventure of the Last Human* es propiedad de YCJY Games. Proyecto de fans sin ánimo de lucro, sin relación con ellos, con Steam ni con Sony.

### Versión de Steam necesaria

App ID 401360, build 1379671 (el título dice v1.1.22B). `CONVERTIR.bat` comprueba el ejecutable y se para si es otra versión.

### Requisitos

- PS Vita con HENkaku, h-encore o Enso, VitaShell y «Unsafe homebrew» activado.
- `ur0:data/libshacccg.suprx` (se extrae en la consola con ShaRKBR33D).
- Unos 150 MB libres en `ux0:`.
- Opcional: CapUnlocker (4.º núcleo), que ayuda al rendimiento.
- **Relojes:** el juego pide la CPU a 500 MHz; sin plugin se queda en 444, que es con lo que se ha medido todo. Subir más los relojes es decisión tuya, con más calor y desgaste.

### Instalación

1. Descarga y descomprime `AquaticVita-herramientas.zip` del release.
2. Con el juego instalado en Steam, haz doble clic en `CONVERTIR.bat`. No descarga el juego ni envía nada. Todo queda en `work/para_la_vita`.
3. Con VitaShell, copia la carpeta `data` a la raíz de `ux0:` (combinar carpetas; los datos van a `ux0:data/aquatic/`), instala `AquaticVita.vpk` y abre **Aquatic Adventure**.

**Sin PC (próxima versión):** copia tu `TheAquaticAdventureOfTheLastHuman.exe` de la carpeta de Steam a `ux0:data/aquatic/`, instala el VPK y ábrelo. La consola saca los archivos del `.exe` y los convierte al primer arranque (unos 5 minutos; no cierres la aplicación). Después puedes borrar el `.exe` de la Vita. Hacen falta unos 400 MB libres durante la conversión.

El primer arranque tarda unos 10 segundos. La consola traduce el código del juego mientras juegas. Para que vaya más rápido, `CONVERTIR.bat -Rapido` lo traduce y compila en el PC: pide [VitaSDK](https://vitasdk.org) y MSYS2 (gcc, cmake y ninja), tarda unos 10-15 minutos y ese VPK es solo para ti.

### Controles

| Botón | Acción |
|---|---|
| Stick izquierdo | Mover el submarino |
| Stick derecho | Apuntar |
| R | Disparar (mantener para cargar) |
| Cruceta izquierda / derecha | Cambiar de arma |
| Cruz | Guardar, leer, cerrar mensajes |
| SELECT + L + R | Menú MODS (solo la letra del juego) |

Los textos del juego muestran los botones de la Vita en lugar de los de Xbox (visto en PC).

### Qué tiene

- **El juego completo** según los datos originales: se ejecutan las 2341 piezas de código del juego y no falta ninguna de las funciones que usa.
- **Español** en el menú de idioma, además de inglés y alemán. La traducción no viene en el repositorio.
- **Los 21 logros de Steam**, con aviso al conseguirlos y una pantalla en el menú principal y en la pausa. Se guardan en `ux0:data/aquatic/save/logros.ini`.
- **Menú MODS** (SELECT + L + R, también en el título): cambiar la letra del juego. Sin trucos: ni modo dios, ni armas, ni saltos a jefes o salas. Hay cinco letras y, además, cada `.ttf` que pongas en `ux0:data/aquatic/fuentes` (hasta 2 MB).
- **Copia de seguridad** de las partidas en cada arranque, en `save/respaldo`.
- Registro de rendimiento y fallos en `ux0:data/aquatic/save/vsrunner.log`.

### Rendimiento medido en la Vita

A 444/222 MHz y sin saltar dibujos.

**VPK público** (`AquaticVita.vpk`, el del release): 8 jefes en pruebas automáticas, 35 s cada uno. De 58,7 a 60 fps de media, sin contar la carga; peor segundo, 45. Con `-Rapido` debería acercarse a la versión personal, pero no se ha medido.

**Versión personal** (código traducido en el PC y algunos atajos que no se publican, porque reproducen partes del juego):

- Los 13 combates y escenas de jefe, de 59,9 a 60 fps de media; peor segundo, 56.
- 37 de las 38 salas medidas, a 60 fps en un punto de cada una. `library` baja a 54 algún segundo y la escena final (`ending`) va a 35.
- 45 minutos seguidos sin cierres.

Tablas completas: [docs/SALAS.md](docs/SALAS.md) y la tabla de jefes del [roadmap](docs/ROADMAP.md).

### Lo que se ha hecho

1. **Arranque.** El juego es GameMaker Studio 1.4 (bytecode 15). Un convertidor pasa sus datos a un formato propio y el motor ejecuta su código. Texturas en DXT5. vitaGL a veces copiaba mal las texturas cuadradas y faltaban piezas del escenario: ahora las copia la CPU.
2. **Minimapa.** El juego dibuja cada casilla del minimapa como un texto suelto, unas 800 por fotograma. El motor guarda las casillas y las repite: `room_forest_upper` pasó de 30 a 60 fps. Las capturas en PC salen idénticas al original píxel a píxel.
3. **Partículas y luces.** Partículas compactas, agrupadas por textura y descartadas si no se ven; a partir de 1000 se crean menos. La capa de luces se dibuja a un cuarto de resolución.
4. **Jefes.** Cada combate se midió y se recortó hasta los 60 fps sin tocar controles, daño, choques ni ritmo. Ejemplos: The Experiment pasó de 46 a 60, The Worm de 50 a 60 y The Forgotten One de 51 a 59,9.
5. **Audio.** El sonido ya no congela el juego tras las explosiones, y los efectos cortos quedan en memoria.
6. **Memoria.** Las texturas dejan un margen de VRAM libre (mínimo medido: 8,6 MB) desde unos errores de GPU del 7 de diciembre.
7. **Fallos del juego.** The Heart of the City cerraba el juego, y varias vistas alejadas dejaban una franja sin oscurecer. Los dos arreglos solo se han visto en PC.
8. **Publicación.** VPK solo con el motor, convertidor desde la copia de Steam y traductor de código en la consola.

### Problemas conocidos

- El juego no se ha completado a mano de principio a fin. Guarda copias de tu partida.
- Tirones al entrar en algunas salas (hasta 1,6 s en la primera carga grande).
- Escena final: 35 fps.
- Errores de GPU el 7 de diciembre, sin causa conocida. No se han repetido desde entonces.
- En la pausa quedan textos sin traducir (HARPOON, LAMP, LOCKED…).
- Se ve un contador de fps en la esquina.

### Compilar

| Carpeta | Qué hay |
|---|---|
| `motor/src` | El motor: máquina virtual de GML, funciones del juego, dibujo (vitaGL), audio, partículas, logros, menú MODS y traductor de código en la consola (`vaot.cpp`) |
| `motor/tools` | `vsconv` (convierte los datos), `vsaot` (traduce el código a C++ en el PC) y `vsdinfo` (inspecciona los datos) |
| `tools/convertir` | `CONVERTIR.bat` y el empaquetado del release |
| `tools` | Utilidades para medir salas, resumir registros y preparar iconos y LiveArea |
| `docs` | Roadmap, fps por sala y estudio previo |

Con CMake y Ninja. PC: `cmake -S motor -B build/pc -G Ninja`. Vita: el mismo comando con `-DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DVS_PUBLICO=ON`. `work/` y `build/` guardan lo que sale del juego y no entran en git.

### Créditos

- *The Aquatic Adventure of the Last Human*: YCJY Games.
- [VitaSDK](https://vitasdk.org) y [vitaGL](https://github.com/Rinnegatamante/vitaGL).
- [stb_image y stb_truetype](https://github.com/nothings/stb) (Sean Barrett) y SDL2 (solo en la versión de PC).
- Letras del menú MODS: Google Fonts, licencia SIL OFL (incluida en el VPK).

### Documentación

- [Roadmap](docs/ROADMAP.md)
- [Fps de cada sala](docs/SALAS.md)
- [Informe de viabilidad y medidas](VIABILIDAD_AQUATIC.md)
- [Estudio previo, hecho antes de las pruebas](docs/VIABILIDAD.md)

## English

Unofficial port of *The Aquatic Adventure of the Last Human* to PS Vita. It is not an emulator: it is a custom engine that reads the original game data and runs it on the console. The data comes from **your own Steam copy**, converted on your PC.

**Version 1.0.0** · Title ID `AQUA00002` · Status: playable on the Vita and almost everything runs at 60 fps, but nobody has finished the game by hand yet. Download: [release v1.0.0](https://github.com/Botarguirix/TAAOTLHVita/releases/latest).

### 🤖 100 % "vibecoded" project

Everything (code, tools, tests and docs) was written by an AI. The user directs, tests on a real PS Vita and gives feedback. There may be bugs nobody has reviewed by hand.

| AI model | Use |
|---|---|
| **Claude Opus 5.5** (Anthropic) | Everything: engine, converter, performance, debugging on the Vita and docs |

Tool: Claude Code.

### ⚠️ Legal notice

- **This project does not support or enable piracy.** You need your own legal copy of the game on Steam. Do not ask for or share game files.
- This repository **does not include the game**: no code, graphics, music or text. Neither the translated code nor the shortcuts of the personal build. What the converter produces comes from the game and is for you only.
- *The Aquatic Adventure of the Last Human* belongs to YCJY Games. Non-profit fan project, not affiliated with them, Steam or Sony.

### Required Steam version

App ID 401360, build 1379671 (the title screen says v1.1.22B). `CONVERTIR.bat` checks the executable and stops if it is a different version.

### Requirements

- PS Vita with HENkaku, h-encore or Enso, VitaShell and "Unsafe homebrew" enabled.
- `ur0:data/libshacccg.suprx` (extract it on the console with ShaRKBR33D).
- About 150 MB free on `ux0:`.
- Optional: CapUnlocker (4th core), which helps performance.
- **Clocks:** the game asks for a 500 MHz CPU; without a plugin it stays at 444, which is what everything was measured at. Raising clocks further is your call, with more heat and wear.

### Installation

1. Download and unzip `AquaticVita-herramientas.zip` from the release.
2. With the game installed on Steam, double-click `CONVERTIR.bat`. It does not download the game or send anything. Everything ends up in `work/para_la_vita`.
3. With VitaShell, copy the `data` folder to the root of `ux0:` (merge folders; the data goes to `ux0:data/aquatic/`), install `AquaticVita.vpk` and open **Aquatic Adventure**.

**Without a PC (next version):** copy your `TheAquaticAdventureOfTheLastHuman.exe` from the Steam folder to `ux0:data/aquatic/`, install the VPK and open it. The console extracts the files from the `.exe` and converts them on first boot (about 5 minutes; do not close the app). Afterwards you can delete the `.exe` from the Vita. About 400 MB free are needed during the conversion.

The first boot takes about 10 seconds. The console translates the game code while you play. For better speed, `CONVERTIR.bat -Rapido` translates and compiles it on the PC: it needs [VitaSDK](https://vitasdk.org) and MSYS2 (gcc, cmake and ninja), takes about 10-15 minutes, and that VPK is for you only.

The converter's messages are in Spanish.

### Controls

| Button | Action |
|---|---|
| Left stick | Move the submarine |
| Right stick | Aim |
| R | Fire (hold to charge) |
| D-pad left / right | Switch weapon |
| Cross | Save, read, close messages |
| SELECT + L + R | MODS menu (game font only) |

### Features

- **The full game** from the original data: all 2341 code entries run and none of the functions it uses is missing.
- **Spanish** in the language menu, besides English and German. The translation is not in the repository.
- **All 21 Steam achievements**, with a pop-up and a screen in the main and pause menus.
- **MODS menu** (SELECT + L + R, also on the title screen): change the game font. No cheats: no god mode, no weapons, no warping.
- Save backup on every boot, in `save/respaldo`.

### Measured performance on the Vita

At 444/222 MHz, without frame skipping.

- **Public VPK** (the release one): 8 bosses in automated tests, 35 s each, 58.7 to 60 fps on average, loading excluded; worst second, 45.
- **Personal build** (code translated on the PC plus unpublished shortcuts): all 13 boss fights and scenes at 59.9-60 fps on average; 37 of 38 rooms at 60 fps; 45 minutes without crashes.

Full tables (in Spanish): [docs/SALAS.md](docs/SALAS.md).

### Known issues

- Nobody has finished the game by hand yet. Back up your save.
- Stutters when entering some rooms (up to 1.6 s on the first big load).
- Ending scene: 35 fps.
- GPU errors on 7 December, cause unknown. They have not happened again since.
- Some pause-menu texts are not translated.
- An fps counter shows in the corner.

### Build

With CMake and Ninja. PC: `cmake -S motor -B build/pc -G Ninja`. Vita: the same command with `-DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DVS_PUBLICO=ON`.

### Credits

*The Aquatic Adventure of the Last Human* by YCJY Games · [VitaSDK](https://vitasdk.org) · [vitaGL](https://github.com/Rinnegatamante/vitaGL) · [stb](https://github.com/nothings/stb) · SDL2 (PC build) · fonts from Google Fonts (SIL OFL).

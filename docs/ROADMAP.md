# Roadmap: The Aquatic Adventure of the Last Human en PS Vita

Actualizado: 2026-12-08. Objetivo: juego completo, fiel al original y a 60 fps.

✅ visto en la Vita · 🖥️ visto solo en PC · 🔧 a medias · ⬜ pendiente · 👤 le toca al usuario

**Ahora:** jugar en la Vita con los botones reales (3.1). **Lo siguiente:** un combate completo (4.1) y los parones de carga (2.4). La intro puede quedarse por debajo de 60.

## Fase 1. Que arranque y se vea bien

| # | Tarea | Estado |
|---|---|---|
| 1.1 | Convertir los datos del juego y pasar su lógica a código nativo | ✅ |
| 1.2 | Arrancar y dibujar título y salas de juego | ✅ |
| 1.3 | Escenario con piezas revueltas o ausentes: corregido en las capturas | ✅ |
| 1.4 | Minimapa rápido. Dos capturas en PC, idénticas al original píxel a píxel | ✅ |
| 1.5 | New Game, intro y llegada a `room_surface` | ✅ |

## Fase 2. Rendimiento

Medido a 444/222 MHz, sin saltar dibujos.

| # | Tarea | Ahora | Terminado cuando | Estado |
|---|---|---|---|---|
| 2.1 | Título e intro | Menú a 60 fps. Intro: 54 de media, mínimo 38 (antes del tope de partículas) | Aceptado así por el usuario | ✅ |
| 2.2 | `room_forest_upper`: partículas, algas fuera de cámara y listas de objetos | 60 fps, mínimo 59 | 60 fps | ✅ |
| 2.3 | Combates de jefe | Ver la tabla de jefes | 60 fps en todo el combate | 🔧 |
| 2.4 | Parones al cargar | 1,6 s en la primera carga grande; 0,3 s en `room_lobster` | Sin parones visibles al cambiar de sala | ⬜ |
| 2.5 | Medir las demás salas y arreglar las lentas | Recorridas las salas de juego, 30 s cada una: 60 fps, salvo `room_ending` (35) y `room_library` (mínimo 54). El recorrido usa un solo punto de cada sala | Tabla completa | 🔧 |

### Jefes, en el orden del juego

Pruebas automáticas de 40 s por jefe en la Vita, con modo dios, a 444/222 MHz y sin saltar dibujos. Media y, entre paréntesis, el peor segundo (sin contar la carga de la sala).

| Jefe | Antes | Con los recortes |
|---|---|---|
| The Worm | 50 (21) | 60 (60) |
| The Fathers | 59 (57), a medio optimizar | 60 (57) |
| The Tranquil | 54 (31) | 60 (55) |
| The Forgotten One | 51 (32) | 59,9 (57, al acabar de cargar) en un combate de 60 s hasta dejarlo al 9 % de vida (8-12, versión con recortes: menos partículas del plancton, nubes grandes sin halo). Sigue el parón de carga al entrar. La corrección de la cámara doble heredada de The Tranquil solo se ha visto en PC |
| The False Light | 58 (51), a medio optimizar | 60 (50 un segundo) |
| The Chain Gang | 60 (56), a medio optimizar | 60 (60), dos veces |
| The Defiler | 55 (31) | 60 (56) |
| The Parasite | 55 (52), a medio optimizar | 60 (60) |
| The Experiment | 46 (18) | 60 (55); un segundo a 52 al disparar el láser |
| The Heart of the City | 60 (56), a medio optimizar | 60 (60) |
| The Guardian, primera parte | 60 (54) | 60 (60) en 65 s, salvo dos segundos a 57 al empezar (8-12) |
| The Guardian, segunda parte (último combate) | 57 (42) | 60 (59) en 173 s, también con 806 instancias; carga al entrar aparte y un segundo a 58 (8-12) |
| Osiris (escena final de texto) | 41 (41), a medio optimizar | 60 (60) durante casi 7 minutos (8-12). El error de GPU del 7-12 no se ha repetido |

Recortes: partículas agrupadas por textura, tope de partículas (a partir de 1000 se crean menos) y capa de luces a un cuarto de resolución. **8-12, The Guardian:** el audio ya no cierra archivos con el candado cogido (congelaba hasta 200 ms tras las explosiones) y los `.ogg` cortos quedan en memoria; los brazos y las nubes de veneno van escritos a mano en `work/motor/guardian.cpp`, que no va en git por reproducir scripts del juego (1.300 huellas idénticas en PC).

**Error de GPU (7-12-2026).** Dos volcados `GPUCRASH`: uno en The Chain Gang y otro a los pocos segundos de abrir el juego. Los volcados no dan la causa. Sospechosa: la capa de luces reducida, que se guardaba a 275x250; las tres pasadas con ese tamaño dieron dos errores y las anteriores, ninguno. Se cambió a 288x256 (lados múltiplos de 32): 6 combates de 60 s seguidos sin error, pero **ha vuelto** el 7-12 a las 22:10 en Osiris, con 50 s de escena (copia del volcado y registro en `work/vita/s3`). Ese cambio no basta. Quedaba menos de 1 MB de VRAM, aunque otra pasada aguantó con 0,3 MB. La prueba anterior de Osiris duraba menos, así que también puede ser algo que pasa en ese punto de la escena. Después, 4 pasadas más (unos 14 minutos en total; una con `save/luzentera` y otra con unas 100 capturas) sin error: no se ha podido repetir, así que la causa sigue sin saberse. No parece un punto fijo de Osiris ni las capturas del agente. `luzentera` no sirve como arreglo: Osiris baja a 41 fps y The Forgotten One a 54. **8-12:** las texturas dejan un margen de VRAM (mínimo libre medido: 8,6 MB, antes menos de 1). Pasada de 45 minutos (jefes dos veces y las salas) sin error. Buena señal, pero no prueba que fuera la causa, porque antes tampoco se repetía a voluntad. Vigilarlo jugando.

The Forgotten One, Osiris y los cinco jefes de la pasada sin error se midieron con 60 s.

## Fase 3. Que se pueda jugar

| # | Tarea | Estado |
|---|---|---|
| 3.1 | 👤 Jugar unos 15 minutos desde New Game con los botones reales y anotar fallos | ⬜ |
| 3.2 | Mover y apuntar: visto en la Vita con entrada automática. Disparar: solo visto en PC | 🔧 |
| 3.3 | Guardar y Continue: funcionan en PC. En la Vita, Continue carga una partida de prueba; falta probarlo con una partida jugada a mano | 🔧 |
| 3.4 | Decidir los botones definitivos (hoy izquierda y derecha de la cruceta hacen de L1 y R1) | 🔧 👤 |
| 3.5 | Revisar música y efectos de oído, incluidas las músicas de jefe con entrada y bucle | ⬜ 👤 |
| 3.6 | Textos legibles en la pantalla de la Vita. Cinco letras a elegir en el menú TRUCOS: Original, Negrita, Normal, Estrecha y Con remates. Además, cada `.ttf` de `ux0:data/aquatic/fuentes` (hasta 2 MB) sale como una letra más. Las 5 y las 15 del paquete, vistas en la Vita en el menú TRUCOS. Fallo: «Estrecha» sale igual que «Normal» (la consola da la misma fuente). Falta leerlas jugando | 🔧 |
| 3.7 | Español en el menú de idioma del juego. Los nombres de los jefes se quedan en inglés. Vistos: menús, HUD, guardado, una holocinta, una mejora de arma, un jefe y Osiris. En la Vita, vistos el menú de idioma y el título. Sin traducir en la pausa: HARPOON, LAMP, LOCKED y demás piezas. Falta repasar el resto jugando (`vsrunner.log` anota "[idioma] sin traducir") | 🖥️ |
| 3.8 | Botones de la Vita en los textos, en lugar de los de Xbox, en los tres idiomas. El alemán no se ha mirado en pantalla | 🖥️ |

## Fase 4. Jefes

Terminado cuando cada combate se juega de principio a fin en la Vita: ataques, muerte del jefe, mejora o salida, y guardado.

| # | Tarea | Estado |
|---|---|---|
| 4.1 | Primer combate completo | ⬜ |
| 4.2 | `room_lobster` volvía sola a `room_surface`: era la muerte del jugador | ✅ |
| 4.3 | `mp_potential_step` (pulpo) y `collision_circle` (grossboss): pasar de aproximadas a fieles. `collision_circle` y `mp_potential_step_object` (The Experiment) se ejecutan sin errores en PC; `mp_potential_step` usa el mismo código, pero no llegó a ejecutarse en la prueba | 🖥️ |
| 4.4 | Los 11 jefes de la tabla, jugados de principio a fin | ⬜ |
| 4.5 | Menú TRUCOS (SELECT + L + R): modo dios, todas las armas, ir a un jefe o a una sala. En la Vita solo se ha visto el modo dios y el salto a jefes en las pruebas automáticas; el menú se abre con SELECT + L + R (botones enviados por el agente). Ahora ocupa casi toda la pantalla (antes salía a la mitad de tamaño) y también se abre en el título | 🖥️ |
| 4.6 | El juego se cerraba en The Heart of the City (dos piezas se destruían la una a la otra sin fin) | 🖥️ |
| 4.7 | Franja sin oscurecer cuando la vista se aleja (The Forgotten One, The Defiler, The Guardian). El primer arreglo no bastó en la Vita; el segundo solo se ha visto en PC | 🖥️ |

## Fase 5. Juego completo

| # | Tarea | Estado |
|---|---|---|
| 5.1 | Partida entera, del principio a los créditos, incluidas la huida y las salas que se derrumban | ⬜ 👤 |
| 5.2 | Zonas secretas, galería de jefes y modo Boss Rush | ⬜ |
| 5.3 | Esquina negra en `room_surface` cuando la vista se inclina (vista en PC) | ⬜ |
| 5.4 | Comparar escenas con el juego original de PC | ⬜ |
| 5.5 | Sesión larga sin cierres ni falta de memoria. Prueba automática de 45 minutos sin cierres y con 8,6 MB de VRAM libre como mínimo; falta jugando a mano | 🔧 |
| 5.6 | Suspender y reanudar la consola | ⬜ |

## Fase 6. Acabado y publicación

| # | Tarea | Estado |
|---|---|---|
| 6.1 | Icono y LiveArea del paquete personal, con las imágenes del usuario (`tools/make_livearea_personal.py`): instalados en la Vita, falta que el usuario los mire. Pendiente: nombre definitivo (hoy «Prueba Aquatic»), quitar el contador de fps y los menús de prueba | 🔧 👤 |
| 6.2 | Los 21 logros de Steam, con sus imágenes: se guardan en `save/logros.ini`, aviso al conseguir uno y pantalla en la fila [Logros] del menú principal y de la pausa, con la letra del juego (español, inglés y alemán; el alemán no se ha mirado). Iconos y textos: `tools/logros_iconos.py` (no van en git). Menús y pantalla, vistos en la Vita; falta ver allí el aviso | 🔧 |
| 6.3 | Instrucciones para preparar los datos desde una copia propia del juego: en el README | ✅ |
| 6.4 | Revisión de privacidad y licencias; primer commit y repositorio. Faltan la licencia y un README completo | 🔧 👤 |
| 6.5 | Publicar solo el código: nada del juego va incluido. Release v1.0.0 (8-12) | ✅ |
| 6.6 | VPK público solo con el motor y `CONVERTIR.bat` (prepara los datos desde la copia de Steam; `-Rapido` traduce el código en el PC). Conversión idéntica a la nuestra; en la Vita (8-12), 8 jefes de 35 s: de 58,7 a 60 fps de media sin la carga, peor segundo 45; `save/vaot_arm` no mejora los fps. Publicado en el release v1.0.0 | ✅ |
| 6.7 | Sin PC: la consola saca `data.win` y los `.ogg` del `.exe` de Steam (CAB con LZX, `motor/src/cab.cpp`) y los convierte al primer arranque, como Momodora 1.2.0 y FTL. En PC, los 48 archivos salen idénticos byte a byte a los de `expand.exe` (6 s). **En la Vita (15-12, .63): del `.exe` al título en 5 min 8 s** (sacar los archivos, unos 2 min; convertir, unos 3 min). Los 364 archivos resultantes, del mismo tamaño que los del PC; `game.vsd` y `paths.bin`, idénticos byte a byte. Repetido el 15-12 con el VPK 1.0.1 definitivo: 5 min, mismos archivos. LiveArea con imágenes modificadas del usuario. Menú MODS sin trucos en el VPK público (solo la letra; sin modo dios, armas, saltos ni archivos de prueba que den ventajas): visto en la Vita | ✅ |

### Logros

9 visibles y 12 ocultos en la [página de Steam](https://steamcommunity.com/stats/401360/achievements). Identificadores y descripciones, comprobados con esa página.

| Logro | Cómo se consigue |
|---|---|
| `ACH_WIN` | Terminar el juego |
| `ACH_FISH_KILLER` | Matar 100 peces |
| `ACH_AUDIOLOGS` | Leer todas las holocintas |
| `ACH_ALL_UPGRADES` | Encontrar todas las mejoras |
| `ACH_HARDCORE_UNLOCK` | Desbloquear el modo Hardcore |
| `ACH_HARDCORE_WIN` | Terminar el modo Hardcore |
| `ACH_SADIST` | Incapacitar a The Tranquil |
| `ACH_BOSSRUSH` | Terminar el Boss Rush |
| `ACH_POSSIMPIBLE` | Terminar sin cajas de mejora |
| 11 de jefes (ocultos): `ACH_WORM`, `ACH_SEAHORSES`, `ACH_OCTOPUS`, `ACH_ZOMBIE`, `ACH_ANGLER`, `ACH_HAMMERHEADS`, `ACH_LOBSTER`, `ACH_GROSS`, `ACH_BLOODRAY`, `ACH_FLOWER`, `ACH_IRONJELLY` | Vencer a cada jefe |
| `ACH_EXTINCTION` (oculto) | Morir |

## Orden recomendado

3.1 → 4.1 → 2.3 → 2.4 → resto de jefes → partida entera → acabado.

Jugar pronto (3.1) y vencer a un jefe (4.1) va antes que afinar todas las salas: es donde pueden salir los fallos más serios.

Fps de cada sala, de peor a mejor: [SALAS.md](SALAS.md).

Medidas y detalles: [informe de viabilidad](../VIABILIDAD_AQUATIC.md).

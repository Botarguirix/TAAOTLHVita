# The Aquatic Adventure of the Last Human en PS Vita: prueba de viabilidad

Fecha: 2026-12-07. Versión de Steam: app 401360, build 1379671. Título del juego: v1.1.22B.

## Veredicto: viable

El juego arranca, empieza una partida nueva y se dibuja en una PS Vita real. Con las optimizaciones actuales, las salas de juego
medidas van de 51 a 60 fps de media. El menú va a 60 y la intro a 54 de media, con un mínimo de 38.

## Cómo es el juego por dentro

- GameMaker Studio 1.4, bytecode 15 (VM): su lógica se puede convertir. Las 2341 entradas de código funcionan como código nativo.
- 57 páginas de texturas; en las pruebas de la Vita hubo hasta 38 cargadas a la vez (143 MB, DXT5).
- Los shaders del juego solo se activan en un objeto de prueba.

## Medidas en la Vita

CPU a 444 MHz y GPU a 222 MHz, sin saltar dibujos. Medias por sala; submarino quieto.

| Sala | Minimapa original | Sin minimapa | Minimapa rápido | Actual |
|---|---|---|---|---|
| Título e intro (no tienen minimapa) | 32 | 31-32 | 30, mínimo 17 | 54, mínimo 38 |
| room_surface (inicio) | 60 | 60 | 58 (4 s) | 58 (4 s) |
| room_harpoon_1 | 46 | 60 | 60 | 60 |
| room_chemical_plant | 39 | 60 | 60 | 60 |
| room_forest_upper (la más pesada de las medidas con minimapa) | 30 | 51 | 46, mínimo 43 | 60, mínimo 59 |
| room_pauls (sala de jefe) | sin medir | 60 | sin medir | 60 |
| room_seahorses (jefe visible y moviéndose) | sin medir | 55 | sin medir | 55 |
| room_lobster (sala de jefe, muy oscura) | 60, lejos del jefe | 46, mínimo 28, 9 s | sin medir | 51, mínimo 35, 8 s |

- El juego dibuja cada casilla del minimapa como un texto suelto, unas 800 por fotograma. El motor ahora guarda esas casillas y
  las repite. Dos capturas en PC salen idénticas al original píxel a píxel.
- Las partículas se guardan compactas, se descartan si no se ven y van directas al lote. Comparado en PC con el método anterior
  en cinco escenas: mismo estado del juego y, como mucho, un píxel distinto por captura.
- En room_seahorses la CPU queda libre y aun así va a 55 fps: parece límite de la GPU, sin confirmar.
- Primer fotograma a los 7-8 segundos. Parón de 1,6 s en la primera carga grande y de 0,3 s al entrar en room_lobster.
- Sin expulsiones de texturas ni fallos de memoria. Queda poca VRAM libre (1-3 MB), pero unos 70 MB de otra memoria gráfica.

## Problema resuelto

Faltaban piezas del escenario o salían revueltas. vitaGL copia las texturas DXT cuadradas de forma asíncrona y algunas llegaban mal:
4 de las 34 revisadas seguían mal incluso después de esperar a la copia. Ahora el motor escribe los bloques con la CPU
(30-50 ms por página de 2048x2048) y en las capturas posteriores el escenario sale completo.

## Partida y controles

- En la Vita, con entrada automática: New Game, intro, llegada a room_surface, arpón recogido, submarino movido con el joystick y mira visible.
- En PC, con mando simulado: además, disparar, guardar en la estación Crossroads y Continue.
- En la Vita se creó el archivo de partida, pero Continue no se ha probado.
- Corrección: una versión anterior decía que el joystick parecía mover el submarino. Era deriva; el mando no se detectaba. Ya está corregido.

## Sin comprobar todavía

- Jugar con los botones físicos y disparar en la Vita. A las salas posteriores al principio se llegó con saltos de prueba.
- Un combate completo. En room_lobster la prueba volvió sola a room_surface; la causa no se ha comprobado (puede ser la muerte).
- Sonido a oído y final del juego.
- Tres funciones faltan o son aproximadas: `effect_create_above` (solo en un objeto de prueba), `mp_potential_step` y `collision_circle`.
- Una esquina negra en room_surface cuando la vista se inclina (vista en PC).

Siguientes pasos: [roadmap](docs/ROADMAP.md). Los datos del juego no se reparten: hacen falta los de una copia propia.

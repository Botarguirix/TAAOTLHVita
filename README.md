# The Aquatic Adventure of the Last Human PSVITA

**Super VIBECODED**

Port en pruebas para PS Vita con un motor propio (no es un emulador). Arranca y empieza partida en la consola, pero aún no es una versión terminada.

## Aviso legal

Proyecto de aficionados, sin relación con los autores del juego. Aquí solo está el código del motor: no hay datos, textos, música ni gráficos del juego. Hace falta una copia legal propia.

## Instalación

El VPK lleva solo el motor. Los datos los preparas tú, en tu PC, desde tu copia de Steam (App ID 401360, build 1379671):

1. Descarga y descomprime `AquaticVita-herramientas.zip` del release.
2. Con el juego instalado en Steam, haz doble clic en `CONVERTIR.bat`. No descarga el juego ni envía nada. Todo queda en `work/para_la_vita`.
3. Con VitaShell, copia la carpeta `data` a la raíz de `ux0:` (combinar carpetas), instala `AquaticVita.vpk` y abre **Aquatic Adventure**.

En la Vita hace falta HENkaku o h-encore, «Unsafe homebrew» activado, unos 150 MB libres y `ur0:data/libshacccg.suprx` (se extrae en la consola con ShaRKBR33D).

La consola traduce el código del juego mientras juegas. Para que vaya más rápido, `CONVERTIR.bat -Rapido` lo traduce y compila en el PC: pide [VitaSDK](https://vitasdk.org) y MSYS2 (gcc, cmake y ninja), y ese VPK es solo para ti. **Los fps de `docs/SALAS.md` son de una versión personal con más atajos; las de aquí irán más lentas.**

Lo que genera el convertidor sale del juego: no lo compartas.

## Controles

| Botón | Acción |
|---|---|
| Stick izquierdo | Mover el submarino |
| Stick derecho | Apuntar |
| R | Disparar (mantener para cargar) |
| Cruceta izquierda / derecha | Cambiar de arma |
| Cruz | Guardar, leer, cerrar mensajes |
| SELECT + L + R | Menú de trucos y cambio de letra |

## Documentación

- [Roadmap](docs/ROADMAP.md)
- [Informe de viabilidad y medidas](VIABILIDAD_AQUATIC.md)
- [Estudio previo, hecho antes de las pruebas](docs/VIABILIDAD.md)

`work/` y `build/` guardan lo que sale del juego y no entran en git.

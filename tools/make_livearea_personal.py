#!/usr/bin/env python3
"""Icono y LiveArea del VPK personal, con las imagenes del usuario (carpeta work/livearea, fuera de git).

icono.png (128x128), submarino.png (960x544, arranque), fondo.png (960x544, fondo de la LiveArea) y logo.jpg (1280x720, boton Iniciar).
Uso:  python tools/make_livearea_personal.py     -> motor/vita/sce_sys_personal (ignorada por git)
"""
import os
from PIL import Image, ImageChops

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ORIGEN = os.path.join(RAIZ, "work", "livearea", "nuevas")
SALIDA = os.path.join(RAIZ, *(["motor", "vita", "sce_sys"] if "--publica" in __import__("sys").argv else ["motor", "vita", "sce_sys_personal"]))   # --publica: las mismas imagenes para el VPK publico


def hacer(origen, destino, tam, recorte=None):
    img = Image.open(os.path.join(ORIGEN, origen)).convert("RGBA")
    img = Image.alpha_composite(Image.new("RGBA", img.size, (0, 0, 0, 255)), img).convert("RGB")
    if recorte:
        img = img.crop(recorte)
    if img.size != tam:
        img = img.resize(tam, Image.Resampling.LANCZOS)
    # paleta: se refina con k-means y se aplica en un segundo paso, porque Pillow solo difumina si se le da la paleta (si no, salen franjas)
    base = min((img.quantize(256, method=m, kmeans=8) for m in (Image.Quantize.MEDIANCUT, Image.Quantize.MAXCOVERAGE)),
               key=lambda c: sum(v * k * k for canal in ImageChops.difference(img, c.convert("RGB")).split() for k, v in enumerate(canal.histogram())))
    q = img.quantize(palette=base, dither=Image.Dither.FLOYDSTEINBERG)
    pal = q.getpalette()[:768]
    q.putpalette(pal + [0] * (768 - len(pal)))   # 8 bits y paleta entera: si no, la Vita da 0x8010113D al instalar
    ruta = os.path.join(SALIDA, destino)
    os.makedirs(os.path.dirname(ruta), exist_ok=True)
    q.save(ruta, optimize=True)
    d = open(ruta, "rb").read()
    v = Image.open(ruta)
    assert v.size == tam and v.mode == "P" and d[24] == 8 and d[25] == 3 and b"tRNS" not in d and len(v.getpalette()) == 768, destino
    print(destino, v.size, len(d), "bytes")


hacer("icono.png", "icon0.png", (128, 128))
hacer("carga.png", "pic0.png", (960, 544))
hacer("fondo.png", "livearea/contents/bg.png", (840, 500), (23, 0, 937, 544))
hacer("inicio.png", "livearea/contents/startup.png", (280, 158), (350, 215, 620, 367))

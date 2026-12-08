#!/usr/bin/env python3
"""Iconos y textos de los logros (opcional), de la pagina publica de Steam del juego (app 401360).

Guarda en <salida> ID.png e ID_gris.png (conseguido y bloqueado) y nombres_en.txt (ID<TAB>nombre<TAB>descripcion).
Son arte y textos del juego: cada usuario los baja en su PC; no van en el repositorio.
Uso:  python tools/logros_iconos.py [salida]     (por defecto work/logros; necesita Pillow)
"""
import io
import os
import re
import sys
import urllib.request

from PIL import Image

APP = 401360
PAGINA = f"https://steamcommunity.com/stats/{APP}/achievements/?l=english"
CDN = f"https://shared.fastly.steamstatic.com/community_assets/images/apps/{APP}/"
LADO = 64


def bajar(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"}), timeout=30) as r:
        return r.read()


def logros(html):
    txt = html.replace('\\\\\\"', '\x01').replace('\\"', '"')
    v = {}
    for m in re.finditer(r'\{"internal_key":\d+,"api_name":"([^"]+)","name":"([^"]*)","description":"([^"]*)".*?'
                         r'"icon_achieved":"([0-9a-f]+\.jpg)","icon_unachieved":"([0-9a-f]+\.jpg)"', txt):
        v.setdefault(m.group(1), tuple(x.replace('\x01', '"') for x in m.groups()[1:]))
    return v


raiz = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
salida = sys.argv[1] if len(sys.argv) > 1 else os.path.join(raiz, "work", "logros")
lista = logros(bajar(PAGINA).decode("utf-8", "replace"))
if not lista:
    sys.exit("No se encontraron logros en la pagina de Steam (cambio el formato?)")
os.makedirs(salida, exist_ok=True)
total = 0
for api, (_, _, si, no) in sorted(lista.items()):
    if not re.fullmatch(r"\w+", api):
        sys.exit("identificador raro: " + repr(api))
    for archivo, suf in ((si, ""), (no, "_gris")):
        d = bajar(CDN + archivo)
        total += len(d)
        Image.open(io.BytesIO(d)).convert("RGBA").resize((LADO, LADO), Image.LANCZOS).save(os.path.join(salida, f"{api}{suf}.png"))
with open(os.path.join(salida, "nombres_en.txt"), "w", encoding="utf-8", newline="\n") as f:
    for api, (n, d, _, _) in sorted(lista.items()):
        f.write(f"{api}\t{n}\t{d}\n")
print(len(lista), "logros,", total, "bytes bajados, en", salida)

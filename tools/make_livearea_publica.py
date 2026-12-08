"""Icono y LiveArea del VPK publico: dibujo propio (burbujas y haces de luz), sin arte del juego. Desde la raiz."""
import os, random
from PIL import Image, ImageDraw, ImageFont
S = 'motor/vita/sce_sys'; os.makedirs(S + '/livearea/contents', exist_ok=True)
F = 'C:/Windows/Fonts/arialbd.ttf'
def dibuja(w, h, texto, ruta, tam):
    random.seed(7); im = Image.new('RGB', (w, h)); d = ImageDraw.Draw(im)
    for y in range(h):
        k = y / h; d.line((0, y, w, y), fill=(int(8 + 20 * (1 - k)), int(30 + 90 * (1 - k)), int(60 + 95 * (1 - k))))
    for n in range(4):
        x = w * (n + .3) / 4; d.polygon([(x, 0), (x + w * .05, 0), (x - w * .06, h), (x - w * .22, h)], fill=(24, 92, 122))
    for n in range(26):
        r = random.uniform(.006, .035) * max(w, h); x, y = random.uniform(0, w), random.uniform(0, h); d.ellipse((x - r, y - r, x + r, y + r), outline=(150, 215, 230), width=max(1, int(r / 6)))
    if texto:
        f = ImageFont.truetype(F, tam); b = d.multiline_textbbox((0, 0), texto, font=f, align='center')
        d.multiline_text(((w - b[2]) / 2, (h - b[3]) / 2), texto, font=f, align='center', fill=(240, 250, 255), stroke_width=max(1, tam // 14), stroke_fill=(5, 25, 45))
    p = im.quantize(255).convert('P'); pal = (p.getpalette() + [0] * 768)[:768]; p.putpalette(pal); p.info.pop('transparency', None); p.save(ruta, bits=8)
dibuja(128, 128, 'AQUATIC\nVITA', S + '/icon0.png', 24)
dibuja(960, 544, 'Aquatic Adventure\nport no oficial', S + '/pic0.png', 60)
dibuja(840, 500, '', S + '/livearea/contents/bg.png', 10)
dibuja(280, 158, 'JUGAR', S + '/livearea/contents/startup.png', 44)

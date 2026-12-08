"""Objetos mas repetidos en las salas cargadas, paginas de textura por sala y eventos por tipo. Uso: salas.py data.win"""
import struct, sys
from collections import Counter
b = open(sys.argv[1], 'rb').read(); u = lambda o: struct.unpack_from('<I', b, o)[0]; st = lambda o: b[o:b.index(b'\0', o)].decode('utf8', 'replace'); o = 8; ch = {}
while o < len(b): ch[b[o:o+4].decode()] = o + 8; o += 8 + u(o + 4)
P = lambda q: [u(q + 4 + 4 * k) for k in range(u(q))]
pag = lambda t: struct.unpack_from('<h', b, t + 20)[0]
S = P(ch['SPRT']); spr = [{pag(t) for t in P(q + 56)} for q in S]
B = [{pag(u(q + 16))} if u(q + 16) else set() for q in P(ch['BGND'])]
O = P(ch['OBJT']); ob = [(st(u(q)), struct.unpack_from('<i', b, q + 4)[0], struct.unpack_from('<i', b, q + 24)[0]) for q in O]
T = P(ch['TXTR']); area = [struct.unpack_from('>II', b, u(t + 4) + 16) for t in T]
R = []
for q in P(ch['ROOM']):
    bg, vw, oo, tl = struct.unpack_from('<4I', b, q + 40); c = Counter(u(i + 8) for i in P(oo)); pg = set()
    for k in c:
        if 0 <= ob[k][1] < len(spr): pg |= spr[ob[k][1]]
    for t in P(tl): pg |= B[u(t + 8)] if u(t + 8) < len(B) else set()
    for g in P(bg):
        d = struct.unpack_from('<i', b, g + 8)[0]
        if 0 <= d < len(B): pg |= B[d]
    R.append((sum(area[p][0] * area[p][1] for p in pg if p >= 0) / 1048576, len(pg), st(u(q)), sum(c.values()), c))
for m, n, nm, t, c in sorted(R, key=lambda x: -x[3])[:6]: print(nm, t, [(ob[k][0], v) for k, v in c.most_common(9)])
R.sort(key=lambda x: -x[0]); print('paginas por sala, MiB en DXT5 (colocado; sin lo que se crea jugando):', [(r[2], r[1], round(r[0])) for r in R[:6]], 'media', round(sum(r[0] for r in R) / len(R)))

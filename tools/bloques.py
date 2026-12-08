"""Bloques de data.win, version y funciones (nombre y usos). Uso: bloques.py data.win [lista_funciones.txt]"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); u = lambda o: struct.unpack_from('<I', b, o)[0]
st = lambda o: b[o:b.index(b'\0', o)].decode('utf8', 'replace'); o = 8; ch = {}
while o < len(b): n = b[o:o+4].decode('latin1'); ch[n] = (o + 8, u(o + 4)); print(n, u(o + 4)); o += 8 + u(o + 4)
g = ch['GEN8'][0]; print('bytecode', b[g + 1], 'nombre', st(u(g + 4)), 'version', struct.unpack_from('<4I', b, g + 44), 'ventana', u(g + 60), u(g + 64))
for c in ('OBJT', 'ROOM', 'SPRT', 'SCPT', 'SOND', 'SHDR', 'FONT', 'BGND', 'PATH', 'TMLN', 'CODE', 'TXTR', 'AUDO', 'EXTN'):
    if c in ch and ch[c][1]: print(c, 'n', u(ch[c][0]), end='; ')
print()
f = ch['FUNC'][0]; fn = sorted(((u(f + 8 + 12 * k), st(u(f + 4 + 12 * k))) for k in range(u(f))), reverse=True)
uso = [x for x in fn if x[0] and x[0] < 1 << 31]; print('funciones', len(fn), 'usadas', len(uso))
if len(sys.argv) > 2: open(sys.argv[2], 'w').write('\n'.join('%s %d' % (n, c) for c, n in uso))
t = ch['TXTR'][0]; tot = 0; tam = {}
for k in range(u(t)):
    p = u(u(t + 4 + 4 * k) + 4); w, h = struct.unpack_from('>II', b, p + 16); tot += w * h * 4; tam[(w, h)] = tam.get((w, h), 0) + 1
print('texturas', round(tot / 1048576, 1), 'MiB RGBA', tam)
r = ch['ROOM'][0]; vis = {}; L = []
for k in range(u(r)):
    q = u(r + 4 + 4 * k); n, _, w, h, sp = struct.unpack_from('<5I', b, q); bg, vw, ob, tl = struct.unpack_from('<4I', b, q + 40)
    v = u(vw + 4); key = (struct.unpack_from('<I4x4x4x', b, v)[0], struct.unpack_from('<8i', b, v + 4)[2:4], struct.unpack_from('<8i', b, v + 4)[6:8], sp)
    vis[key] = vis.get(key, 0) + 1; L.append((u(ob), u(tl), st(n), w, h))
for k, v in sorted(vis.items(), key=lambda x: -x[1])[:10]: print('vista activa %d %s -> %s a %d: %d salas' % (*k, v))
for x in sorted(L, reverse=True)[:10]: print('sala inst %d tiles %d %s %dx%d' % x)
print('max tiles', max(L, key=lambda x: x[1]), 'media inst', sum(x[0] for x in L) // len(L))
s = ch['SHDR'][0]; print('shaders', [st(u(u(s + 4 + 4 * k))) for k in range(u(s))])
s = ch['CODE'][0]; print('codigo', len({u(s + 4 + 4 * k) for k in range(u(s))}), 'bytes', sum(u(u(s + 4 + 4 * k) + 4) for k in range(u(s))))
print('scripts', [st(u(u(ch['SCPT'][0] + 4 + 4 * k))) for k in range(u(ch['SCPT'][0]))])

"""Exporta los shaders de data.win. Uso: shaders.py data.win carpeta"""
import struct, sys, os
b = open(sys.argv[1], 'rb').read(); u = lambda o: struct.unpack_from('<I', b, o)[0]
st = lambda o: b[o:b.index(b'\0', o)]; o = 8; os.makedirs(sys.argv[2], exist_ok=True)
while b[o:o+4] != b'SHDR': o += 8 + u(o + 4)
for k in range(u(o + 8)):
    p = u(o + 12 + 4 * k); print(k, st(u(p)).decode())
    for j, e in enumerate(('esv', 'esf', 'glv', 'glf')): open('%s/%d.%s' % (sys.argv[2], k, e), 'wb').write(st(u(p + 8 + 4 * j)))

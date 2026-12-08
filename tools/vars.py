"""Variables integradas que usa data.win (bytecode 15) y cuantas veces"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); u = lambda o: struct.unpack_from('<I', b, o)[0]; st = lambda o: b[o:b.index(b'\0', o)].decode(); o = 8
while b[o:o+4] != b'VARI': o += 8 + u(o + 4)
r = {}
for p in range(o + 20, o + 8 + u(o + 4), 20):
    n, i, v, c = struct.unpack_from('<Iiii', b, p)
    if v == -6: r[st(n)] = r.get(st(n), 0) + c
print(*sorted('%s:%d' % x for x in r.items()))

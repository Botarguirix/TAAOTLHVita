"""Secciones del exe, datos anadidos al final y bloques FORM/CAB. Uso: mirar_exe.py EXE"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); pe = struct.unpack_from('<I', b, 0x3c)[0]
n, = struct.unpack_from('<H', b, pe + 6); o, = struct.unpack_from('<H', b, pe + 20); ep, = struct.unpack_from('<I', b, pe + 40); end = 0
print('maquina %x fecha %d entrada %x total %d' % (*struct.unpack_from('<H', b, pe + 4), struct.unpack_from('<I', b, pe + 8)[0], ep, len(b)))
for k in range(n):
    s = pe + 24 + o + 40 * k; nm = b[s:s+8].rstrip(b'\0'); vs, va, rs, ro = struct.unpack_from('<IIII', b, s + 8); end = max(end, ro + rs)
    print(nm, 'va %x vs %d raw %x size %d' % (va, vs, ro, rs))
print('fin secciones %x, anadido %d, empieza %r' % (end, len(b) - end, b[end:end+16]))
for m in (b'FORM', b'MSCF', b'GEN8', b'CODE', b'VARI', b'FUNC', b'STRG', b'TXTR', b'LZMA', b'7z\xbc\xaf', b'Inno', b'Nullsoft', b'gml_Object_', b'gml_Script_', b'.bind', b'steam_api', b'YoYo', b'love', b'Unity'):
    p = []; i = b.find(m); c = 0
    while i >= 0:
        c += 1
        if len(p) < 6: p.append(hex(i))
        i = b.find(m, i + 1)
    print(m, c, p)

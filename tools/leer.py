"""Pasa el codigo intermedio (build/aot_gen) a algo legible con nombres. Uso: leer.py data.win carpeta_aot patron_de_evento [max_lineas]"""
import struct, re, glob, sys
b = open(sys.argv[1], 'rb').read(); u = lambda o: struct.unpack_from('<I', b, o)[0]; st = lambda o: b[o:b.index(b'\0', o)].decode('latin1'); ch = {}; o = 8
while o < len(b) - 8: ch[b[o:o+4].decode()] = (o + 8, u(o + 4)); o += 8 + u(o + 4)
v, n = ch['VARI']; V = []
for k in range((n - 12) // 20):
    x = st(u(v + 12 + 20 * k))
    if x not in V: V.append(x)
f = ch['FUNC'][0]; F = []
for k in range(u(f)): F.append(st(u(f + 4 + 12 * k)))
q = ch['STRG'][0]; S = [st(u(q + 4 + 4 * k) + 4) for k in range(u(q))]
q = ch['OBJT'][0]; O = [st(u(u(q + 4 + 4 * k))) for k in range(u(q))]
sys.stdout.reconfigure(encoding='utf8')
T = {'-1': 'self', '-2': 'other', '-5': 'global'}
CM = {'1': '<', '2': '<=', '3': '==', '4': '!=', '5': '>=', '6': '>'}; mx = int(sys.argv[4]) if len(sys.argv) > 4 else 10**9; pat = re.compile(sys.argv[3])
ob = lambda i: T.get(i, O[int(i)] if i.lstrip('-').isdigit() and 0 <= int(i) < len(O) else i)
def lim(l):
    l = re.sub(r'readSelf\(g, ctx, (\d+), (\w+)\)', lambda m: f'{m[2]} = {V[int(m[1])]}', l); l = re.sub(r'writeSelf\(g, ctx, (\d+), (\w+)\)', lambda m: f'{V[int(m[1])]} := {m[2]}', l)
    l = re.sub(r'readGlobal\(g, ctx, (\d+), (\w+)\)', lambda m: f'{m[2]} = global.{V[int(m[1])]}', l); l = re.sub(r'writeGlobal\(g, ctx, (\d+), (\w+)\)', lambda m: f'global.{V[int(m[1])]} := {m[2]}', l)
    l = re.sub(r'g\.vmRead\(ctx, ([-\w]+), (\d+), \w+, (\w+), (\w+), (\w+)\)', lambda m: f'{m[5]} = {ob(m[1])}.{V[int(m[2])]}[{m[3]},{m[4]}]', l)
    l = re.sub(r'g\.vmWrite\(ctx, ([-\w]+), (\d+)', lambda m: f'WRITE {ob(m[1])}.{V[int(m[2])]} (', l)
    l = re.sub(r'g\.vmCallFn\((\d+), ctx, \w+, (\d+)\)', lambda m: f'{F[int(m[1])]}/{m[2]}', l); l = re.sub(r'pushStr\(g, (\w+), (\d+)\)', lambda m: f'{m[1]} = "{S[int(m[2])]}"', l)
    l = re.sub(r'cmpK?\(g, (\d), (\w+), ([^)]+)\)', lambda m: f'({m[2]} {CM.get(m[1], m[1])} {m[3]})', l)
    return re.sub(r'av\[\d+\] = std::move\((\w+)\);', r'\1,', l).replace('Value((double)', '(').replace('; goto', ' goto')
for p in sorted(glob.glob(sys.argv[2] + '/aot_0*.cpp')):
    on = False; c = 0
    for l in open(p, encoding='utf8'):
        if l.startswith('// gml_'): on = bool(pat.search(l)); c = 0
        if on and c < mx:
            t = l.strip()
            if t in ('', ';') or t.startswith(('drop(', 'Value s0', 'int row', '{ bool t')) : continue
            print(lim(t)); c += 1

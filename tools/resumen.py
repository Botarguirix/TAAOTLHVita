# Media por sala de un registro de la Vita (lineas [perf] de cada segundo). Uso: resumen.py vsrunner.log
import re,sys,collections
d=collections.OrderedDict()
for l in open(sys.argv[1],encoding='utf-8',errors='replace'):
    m=re.match(r'\[perf\] \[[^\]]+\] (room_\w+) fps (\d+) .*?logica ([\d.]+)/(\d+) ms \| render ([\d.]+)/(\d+) ms \| espera gpu ([\d.]+)',l)
    if m: d.setdefault(m[1],[]).append([float(x) for x in m.groups()[1:]])
for k,v in d.items():
    v=v[3:] if len(v)>6 else v; n=len(v); c=list(zip(*v)); f=lambda i:sum(c[i])/n
    print(f'{k:24} seg {n:3} fps {f(0):5.1f} min {min(c[0]):.0f} logica {f(1):5.1f} dibujo {f(3):5.1f} espera {f(5):5.1f}')

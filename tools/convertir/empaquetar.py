"""Prepara lo que se adjunta al release, en build/release: AquaticVita.vpk (solo motor) y AquaticVita-herramientas.zip. Desde la raiz, tras compilar
build/publico (-DVS_PUBLICO=ON) y build/herramientas (-DVS_TOOLS_ONLY=ON). Se niega si el VPK lleva algo que no sea del motor."""
import glob, hashlib, os, re, subprocess, sys, zipfile
os.makedirs('build/release', exist_ok=True); V = 'build/release/AquaticVita.vpk'; Z = 'build/release/AquaticVita-herramientas.zip'
c = open('build/publico/CMakeCache.txt').read()
if 'VS_PUBLICO:BOOL=ON' not in c or 'VS_RAPIDO:BOOL=ON' in c: sys.exit('build/publico no es el VPK publico')
a = zipfile.ZipFile('build/publico/vsvita.vpk')
with zipfile.ZipFile(V, 'w', zipfile.ZIP_DEFLATED) as z:
    for i in a.infolist(): z.writestr(i, a.read(i))
    for d, g in (('fuentes', 'work/fuentes/*.ttf'), ('fuentes/licencias', 'work/fuentes_licencias/*.txt')):   # letras libres (SIL OFL)
        for f in sorted(glob.glob(g)): z.write(f, d + '/' + os.path.basename(f))
z = zipfile.ZipFile(V); ok = re.compile(r'eboot\.bin|sce_sys/(param\.sfo|icon0\.png|pic0\.png|livearea/contents/(bg\.png|startup\.png|template\.xml))|fuentes/[^/]+\.ttf|fuentes/licencias/[^/]+\.txt')
malos = [n for n in z.namelist() if not ok.fullmatch(n)]
for n in ('icon0.png', 'pic0.png', 'livearea/contents/bg.png', 'livearea/contents/startup.png'):
    if z.read('sce_sys/' + n) != open('motor/vita/sce_sys/' + n, 'rb').read(): malos.append(n)
if malos: sys.exit('NO PUBLICAR, sobra: %s' % malos)
B = 'AquaticVita/'
with zipfile.ZipFile(Z, 'w', zipfile.ZIP_DEFLATED) as h:
    for f in subprocess.run(['git', 'ls-files', '-co', '--exclude-standard'], capture_output=True, text=True, encoding='utf8').stdout.split('\n'):
        if f and f not in ('CLAUDE.md', '.gitignore'): h.write(f, B + f)
    h.write(V, B + 'AquaticVita.vpk')
    for n in ('vsconv', 'vsaot'): h.write('build/herramientas/%s.exe' % n, B + 'herramientas/%s.exe' % n)
for p in (V, Z): print(p, os.path.getsize(p), hashlib.sha256(open(p, 'rb').read()).hexdigest())
